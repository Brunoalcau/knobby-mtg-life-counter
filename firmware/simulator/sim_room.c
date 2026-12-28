#include "sim_board.h"
#include "ar_hal_room.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

/* Rooms between simulators of the same computer. They only listen on the
 * computer itself, so nobody on the network can reach them. The code is checked
 * by the host; on a board, that is up to the Wi-Fi network of the room.
 *
 * On the wire: the code, one byte of answer, then messages after their size.
 *
 * A guest can also join the room of a real board, once the person has put the
 * computer in the Wi-Fi network of that room. The network already asked for the
 * code, so it is not sent, and a size of 0 is a heartbeat: see room.c there. */

#define RETRY_MS 500
#define BOARD_NETWORK 0xC0A80400u  /* 192.168.4.0/24, where the board is .1 */
#define BOARD_CONNECT_MS 1000
#define BOARD_HEARTBEAT_MS 1000
#define BOARD_SILENCE_MS 3500
#define ANSWER_YES 'Y'
#define ANSWER_NO 'N'
#define ANSWER_FULL 'F'

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0  /* macOS uses SO_NOSIGPIPE */
#endif

bool sim_room_supported = true;
uint16_t sim_room_port = 4080;
bool sim_room_finds_boards;
uint32_t sim_room_board;

typedef struct {
    int socket;  /* -1: none */
    bool admitted;
    bool board;  /* the other side is a real one */
    uint32_t heard_at;
    uint32_t said_at;
    uint8_t in[4 * (AR_ROOM_MESSAGE_MAX + 1)];
    size_t used;
} link_t;

static ar_room_status_t status = {.state = AR_ROOM_OFF};
static int door = -1;
/* Of the guests; a guest uses the first one for the host. */
static link_t links[AR_ROOM_GUESTS_MAX] = {{.socket = -1}, {.socket = -1}, {.socket = -1}};
static char joining_code[AR_ROOM_CODE_DIGITS + 1];
static uint16_t visits;
static uint32_t tried_at;

static bool hosting(void) { return door >= 0; }

static struct sockaddr_in here(void)
{
    return (struct sockaddr_in){.sin_family = AF_INET, .sin_port = htons(sim_room_port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
}

static void set_up(int connection)
{
    const int yes = 1;

    fcntl(connection, F_SETFL, fcntl(connection, F_GETFL) | O_NONBLOCK);
    setsockopt(connection, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
#ifdef SO_NOSIGPIPE
    setsockopt(connection, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof(yes));
#endif
}

/* What arrived before stays, to be read. */
static void drop(int place)
{
    if (links[place].socket >= 0) close(links[place].socket);
    links[place].socket = -1;
    if (hosting()) status.visit[place] = 0;
    else if (status.state == AR_ROOM_JOINED) status.state = AR_ROOM_LOST;
}

static void begin(int place, int connection)
{
    set_up(connection);
    links[place] = (link_t){.socket = connection, .heard_at = sim_now_ms, .said_at = sim_now_ms};
}

static void take_out(link_t *link, size_t size)
{
    link->used -= size;
    memmove(link->in, link->in + size, link->used);
}

/* 0 when the computer is not in the network of a board. */
static uint32_t find_board(void)
{
    struct ifaddrs *all;
    uint32_t found = sim_room_board;

    if (found != 0 || !sim_room_finds_boards || getifaddrs(&all) != 0) return found;
    for (const struct ifaddrs *one = all; one != NULL; one = one->ifa_next) {
        if (one->ifa_addr == NULL || one->ifa_addr->sa_family != AF_INET) continue;
        uint32_t own = ntohl(((const struct sockaddr_in *)one->ifa_addr)->sin_addr.s_addr);
        if ((own & 0xFFFFFF00u) == BOARD_NETWORK) found = htonl(BOARD_NETWORK | 1);
    }
    freeifaddrs(all);
    return found;
}

static bool call_board(uint32_t address)
{
    const struct sockaddr_in board = {.sin_family = AF_INET, .sin_port = htons(sim_room_port), .sin_addr.s_addr = address};
    int connection = socket(AF_INET, SOCK_STREAM, 0);
    int problem = 0;
    socklen_t size = sizeof(problem);

    if (connection < 0) return false;
    set_up(connection);
    if (connect(connection, (const struct sockaddr *)&board, sizeof(board)) != 0) {
        struct pollfd wait = {.fd = connection, .events = POLLOUT};
        if (errno != EINPROGRESS || poll(&wait, 1, BOARD_CONNECT_MS) != 1 ||
            getsockopt(connection, SOL_SOCKET, SO_ERROR, &problem, &size) != 0 || problem != 0) {
            close(connection);
            return false;
        }
    }
    begin(0, connection);
    links[0].board = true;
    return true;
}

static void call_host(void)
{
    uint32_t board = find_board();
    if (board != 0) {
        bool called = call_board(board);
        tried_at = sim_now_ms;
        if (!called && status.state == AR_ROOM_JOINING) status.state = AR_ROOM_NOT_FOUND;
        return;
    }
    const struct sockaddr_in host = here();
    int connection = socket(AF_INET, SOCK_STREAM, 0);

    tried_at = sim_now_ms;
    if (connection >= 0 && connect(connection, (const struct sockaddr *)&host, sizeof(host)) == 0) {
        begin(0, connection);
        if (send(connection, joining_code, AR_ROOM_CODE_DIGITS, MSG_NOSIGNAL) == AR_ROOM_CODE_DIGITS) return;
        drop(0);
    } else if (connection >= 0) {
        close(connection);
    }
    if (status.state == AR_ROOM_JOINING) status.state = AR_ROOM_NOT_FOUND;
}

static void let_in(void)
{
    int guest = accept(door, NULL, NULL);
    int place = 0;

    if (guest < 0) return;
    while (place < AR_ROOM_GUESTS_MAX && links[place].socket >= 0) place++;
    if (place == AR_ROOM_GUESTS_MAX) {
        set_up(guest);
        (void)!send(guest, &(char){ANSWER_FULL}, 1, MSG_NOSIGNAL);
        close(guest);
        return;
    }
    begin(place, guest);
}

static void check_code(int place)
{
    link_t *link = &links[place];
    bool right = memcmp(link->in, status.code, AR_ROOM_CODE_DIGITS) == 0;
    char answer = right ? ANSWER_YES : ANSWER_NO;

    take_out(link, AR_ROOM_CODE_DIGITS);
    if (send(link->socket, &answer, 1, MSG_NOSIGNAL) != 1 || !right) {
        link->used = 0;
        drop(place);
        return;
    }
    link->admitted = true;
    if (++visits == 0) visits = 1;
    status.visit[place] = visits;
}

static void hear_answer(void)
{
    char answer = (char)links[0].in[0];

    take_out(&links[0], 1);
    if (answer == ANSWER_YES) {
        links[0].admitted = true;
        status.state = AR_ROOM_JOINED;
        return;
    }
    /* Who was in keeps trying: it may be another room, for a moment. */
    if (status.state == AR_ROOM_JOINING) status.state = answer == ANSWER_FULL ? AR_ROOM_FULL : AR_ROOM_WRONG_CODE;
    links[0].used = 0;
    drop(0);
}

static void hear(int place)
{
    link_t *link = &links[place];

    while (link->socket >= 0 && link->used < sizeof(link->in)) {
        ssize_t count = recv(link->socket, link->in + link->used, sizeof(link->in) - link->used, 0);
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
        if (count <= 0) {
            if (!link->admitted && !hosting() && status.state == AR_ROOM_JOINING) status.state = AR_ROOM_FAILED;
            drop(place);
            break;
        }
        link->used += (size_t)count;
        link->heard_at = sim_now_ms;
        if (link->admitted) continue;
        if (hosting() && link->used >= AR_ROOM_CODE_DIGITS) check_code(place);
        else if (!hosting()) hear_answer();
    }
}

/* Out of reach, a board only goes silent. */
static void keep_board(void)
{
    link_t *link = &links[0];

    if (link->socket < 0 || !link->board) return;
    if (sim_now_ms - link->heard_at >= BOARD_SILENCE_MS && link->used < sizeof(link->in)) {
        if (status.state == AR_ROOM_JOINING) status.state = AR_ROOM_FAILED;
        drop(0);
    } else if (link->admitted && sim_now_ms - link->said_at >= BOARD_HEARTBEAT_MS) {
        link->said_at = sim_now_ms;
        if (send(link->socket, &(uint8_t){0}, 1, MSG_NOSIGNAL) != 1) drop(0);
    }
}

static void work(void)
{
    if (hosting()) {
        let_in();
        for (int i = 0; i < AR_ROOM_GUESTS_MAX; i++) hear(i);
        return;
    }
    if (status.state == AR_ROOM_LOST && links[0].socket < 0 && links[0].used == 0 && sim_now_ms - tried_at >= RETRY_MS) call_host();
    if (status.state == AR_ROOM_JOINING || status.state == AR_ROOM_JOINED || status.state == AR_ROOM_LOST) hear(0);
    keep_board();
}

bool ar_hal_room_available(void) { return sim_room_supported; }

void ar_hal_room_open(void)
{
    const struct sockaddr_in address = here();
    const int yes = 1;

    ar_hal_room_close();
    if (!sim_room_supported) return;
    door = socket(AF_INET, SOCK_STREAM, 0);
    if (door >= 0) {
        setsockopt(door, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
        fcntl(door, F_SETFL, O_NONBLOCK);
    }
    if (door < 0 || bind(door, (const struct sockaddr *)&address, sizeof(address)) != 0 || listen(door, AR_ROOM_GUESTS_MAX) != 0) {
        if (door >= 0) close(door);
        door = -1;
        status.state = AR_ROOM_FAILED;
        return;
    }
    /* 4294967296 is not a multiple of 100000000: the last part is refused. */
    uint32_t number;
    do number = ar_hal_random(); while (number >= 4200000000u);
    snprintf(status.code, sizeof(status.code), "%08u", (unsigned)(number % 100000000u));
    status.state = AR_ROOM_OPEN;
}

void ar_hal_room_join(const char *code)
{
    ar_hal_room_close();
    if (!sim_room_supported) return;
    snprintf(joining_code, sizeof(joining_code), "%s", code);
    status.state = AR_ROOM_JOINING;
    if (strlen(joining_code) == AR_ROOM_CODE_DIGITS) call_host();
    else status.state = AR_ROOM_WRONG_CODE;
}

void ar_hal_room_close(void)
{
    if (door >= 0) close(door);
    door = -1;
    for (int i = 0; i < AR_ROOM_GUESTS_MAX; i++) {
        if (links[i].socket >= 0) close(links[i].socket);
        links[i] = (link_t){.socket = -1};
    }
    memset(joining_code, 0, sizeof(joining_code));
    status = (ar_room_status_t){.state = AR_ROOM_OFF};
}

void ar_hal_room_status(ar_room_status_t *copy)
{
    work();
    *copy = status;
}

bool ar_hal_room_send(int place, const void *message, size_t size)
{
    uint8_t frame[AR_ROOM_MESSAGE_MAX + 1];

    if (place < 0 || place >= AR_ROOM_GUESTS_MAX || size < 1 || size > AR_ROOM_MESSAGE_MAX) return false;
    if (links[place].socket < 0 || !links[place].admitted) return false;
    frame[0] = (uint8_t)size;
    memcpy(frame + 1, message, size);
    if (send(links[place].socket, frame, size + 1, MSG_NOSIGNAL) == (ssize_t)(size + 1)) return true;
    drop(place);
    return false;
}

size_t ar_hal_room_receive(int *place, void *message)
{
    work();
    for (int i = 0; i < AR_ROOM_GUESTS_MAX; i++) {
        link_t *link = &links[i];
        if (!link->admitted || link->used == 0) continue;
        while (link->board && link->used > 0 && link->in[0] == 0) take_out(link, 1);  /* heartbeats */
        if (link->used == 0) continue;
        size_t size = link->in[0];
        if (size < 1 || size > AR_ROOM_MESSAGE_MAX) {  /* not one of ours */
            link->used = 0;
            drop(i);
            continue;
        }
        if (link->used < size + 1) {
            if (link->socket < 0) link->used = 0;  /* the rest will not come */
            continue;
        }
        memcpy(message, link->in + 1, size);
        take_out(link, size + 1);
        *place = i;
        return size;
    }
    return 0;
}
