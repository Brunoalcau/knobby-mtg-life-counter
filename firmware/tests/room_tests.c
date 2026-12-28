#include "ar_hal_room.h"
#include "sim_board.h"

#include <arpa/inet.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

/* The link between devices, with one process for each device. This process
 * tells them what to do, one thing at a time, so the order never changes. */

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); \
            exit(1); \
        } \
    } while (0)

#define DEVICES 5
#define HOST 0
#define WAIT_TRIES 2000  /* of 1 ms */

typedef enum { DO_OPEN, DO_JOIN, DO_CLOSE, DO_STATUS, DO_SEND, DO_RECEIVE } action_t;

typedef struct {
    action_t action;
    int place;
    size_t size;
    uint32_t pass_ms;
    char code[AR_ROOM_CODE_DIGITS + 1];
    uint8_t message[AR_ROOM_MESSAGE_MAX];
} order_t;

typedef struct {
    ar_room_status_t status;
    bool sent;
    int place;
    size_t size;
    uint8_t message[AR_ROOM_MESSAGE_MAX];
} answer_t;

static struct {
    pid_t process;
    int link;
} devices[DEVICES];

static bool transfer(int link, void *data, size_t size, bool out)
{
    uint8_t *at = data;

    while (size > 0) {
        ssize_t count = out ? write(link, at, size) : read(link, at, size);
        if (count <= 0) return false;
        at += count;
        size -= (size_t)count;
    }
    return true;
}

static void be_device(int link)
{
    order_t order;

    while (transfer(link, &order, sizeof(order), false)) {
        answer_t answer = {0};
        sim_now_ms += order.pass_ms;
        switch (order.action) {
        case DO_OPEN: ar_hal_room_open(); break;
        case DO_JOIN: ar_hal_room_join(order.code); break;
        case DO_CLOSE: ar_hal_room_close(); break;
        case DO_STATUS: break;
        case DO_SEND: answer.sent = ar_hal_room_send(order.place, order.message, order.size); break;
        case DO_RECEIVE: answer.size = ar_hal_room_receive(&answer.place, answer.message); break;
        }
        ar_hal_room_status(&answer.status);
        if (!transfer(link, &answer, sizeof(answer), true)) break;
    }
    _exit(0);
}

static void turn_on(int device)
{
    int ends[2];

    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, ends) == 0);
    fflush(NULL);
    devices[device].process = fork();
    CHECK(devices[device].process >= 0);
    if (devices[device].process == 0) {
        close(ends[0]);
        for (int i = 0; i < DEVICES; i++) {
            if (i != device && devices[i].process > 0) close(devices[i].link);
        }
        be_device(ends[1]);
    }
    close(ends[1]);
    devices[device].link = ends[0];
}

/* No goodbye, as when the battery ends. */
static void turn_off(int device)
{
    kill(devices[device].process, SIGKILL);
    CHECK(waitpid(devices[device].process, NULL, 0) == devices[device].process);
    close(devices[device].link);
    devices[device].process = 0;
}

static answer_t tell(int device, order_t order)
{
    answer_t answer;

    CHECK(transfer(devices[device].link, &order, sizeof(order), true));
    CHECK(transfer(devices[device].link, &answer, sizeof(answer), false));
    return answer;
}

static ar_room_status_t status_of(int device) { return tell(device, (order_t){.action = DO_STATUS}).status; }

/* The host only notices others while it works too. */
static void wait_for(int device, ar_room_state_t state)
{
    for (int i = 0; i < WAIT_TRIES; i++) {
        if (devices[HOST].process > 0) status_of(HOST);
        if (status_of(device).state == state) return;
        usleep(1000);
    }
    fprintf(stderr, "device %d: state %d, not %d\n", device, status_of(device).state, state);
    exit(1);
}

static int guests_in(void)
{
    ar_room_status_t status = status_of(HOST);
    int count = 0;

    for (int i = 0; i < AR_ROOM_GUESTS_MAX; i++) count += status.visit[i] != 0;
    return count;
}

static void wait_for_guests(int count)
{
    for (int i = 0; i < WAIT_TRIES && guests_in() != count; i++) usleep(1000);
    CHECK(guests_in() == count);
}

static void join(int device, const char *code)
{
    order_t order = {.action = DO_JOIN};
    snprintf(order.code, sizeof(order.code), "%s", code);
    tell(device, order);
}

static bool say(int device, int place, uint8_t first, size_t size)
{
    order_t order = {.action = DO_SEND, .place = place, .size = size};
    for (size_t i = 0; i < size && i < sizeof(order.message); i++) order.message[i] = (uint8_t)(first + i);
    return tell(device, order).sent;
}

/* Returns the place it came from. */
static int hear(int device, uint8_t first, size_t size)
{
    answer_t answer = {0};

    for (int i = 0; i < WAIT_TRIES && answer.size == 0; i++) {
        answer = tell(device, (order_t){.action = DO_RECEIVE});
        if (answer.size == 0) usleep(1000);
    }
    CHECK(answer.size == size);
    for (size_t i = 0; i < size; i++) CHECK(answer.message[i] == (uint8_t)(first + i));
    return answer.place;
}

static bool silent(int device)
{
    usleep(20000);
    return tell(device, (order_t){.action = DO_RECEIVE}).size == 0;
}

static ar_room_status_t open_room(void)
{
    ar_room_status_t status = tell(HOST, (order_t){.action = DO_OPEN}).status;
    CHECK(status.state == AR_ROOM_OPEN && strlen(status.code) == AR_ROOM_CODE_DIGITS);
    CHECK(strspn(status.code, "0123456789") == AR_ROOM_CODE_DIGITS);
    return status;
}

static void test_only_the_code_lets_in(void)
{
    join(1, "12345678");
    CHECK(status_of(1).state == AR_ROOM_NOT_FOUND);

    ar_room_status_t room = open_room();
    char wrong[AR_ROOM_CODE_DIGITS + 1];
    memcpy(wrong, room.code, sizeof(wrong));
    wrong[7] = wrong[7] == '9' ? '0' : (char)(wrong[7] + 1);
    join(1, wrong);
    wait_for(1, AR_ROOM_WRONG_CODE);
    CHECK(guests_in() == 0 && !say(1, 0, 1, 4));
    join(1, "123");
    CHECK(status_of(1).state == AR_ROOM_WRONG_CODE);

    join(1, room.code);
    wait_for(1, AR_ROOM_JOINED);
    CHECK(guests_in() == 1);
    CHECK(status_of(1).code[0] == '\0');  /* a guest does not show it again */
}

static void test_messages_arrive_whole_and_in_order(void)
{
    CHECK(say(1, 0, 10, 1) && say(1, 0, 20, AR_ROOM_MESSAGE_MAX) && say(1, 0, 30, 7));
    CHECK(hear(HOST, 10, 1) == 0 && hear(HOST, 20, AR_ROOM_MESSAGE_MAX) == 0 && hear(HOST, 30, 7) == 0);
    /* More than the receiver holds at once. */
    for (int i = 0; i < 40; i++) CHECK(say(HOST, 0, (uint8_t)i, 200));
    for (int i = 0; i < 40; i++) hear(1, (uint8_t)i, 200);
    CHECK(silent(1) && silent(HOST));
    CHECK(!say(1, 0, 0, 0) && !say(1, 0, 0, AR_ROOM_MESSAGE_MAX + 1) && !say(HOST, 1, 0, 4));
    CHECK(status_of(1).state == AR_ROOM_JOINED);
}

static void test_room_for_four(void)
{
    ar_room_status_t room = status_of(HOST);

    join(2, room.code);
    wait_for(2, AR_ROOM_JOINED);
    join(3, room.code);
    wait_for(3, AR_ROOM_JOINED);
    join(4, room.code);
    wait_for(4, AR_ROOM_FULL);
    CHECK(guests_in() == 3);

    /* Each one hears only what is for it. */
    for (int place = 0; place < 3; place++) CHECK(say(HOST, place, (uint8_t)(50 + place), 9));
    for (int place = 0; place < 3; place++) hear(1 + place, (uint8_t)(50 + place), 9);
    for (int place = 0; place < 3; place++) {
        CHECK(say(1 + place, 0, 60, 5));
        CHECK(hear(HOST, 60, 5) == place);
        CHECK(silent(1 + place));
    }
}

static void test_a_place_changes_hands(void)
{
    ar_room_status_t before = status_of(HOST);

    /* The last words of who leaves still arrive. */
    CHECK(say(2, 0, 70, 3));
    tell(2, (order_t){.action = DO_CLOSE});
    CHECK(status_of(2).state == AR_ROOM_OFF);
    CHECK(hear(HOST, 70, 3) == 1);
    wait_for_guests(2);
    CHECK(status_of(HOST).visit[1] == 0 && !say(HOST, 1, 0, 4));

    join(4, before.code);
    wait_for(4, AR_ROOM_JOINED);
    ar_room_status_t after = status_of(HOST);
    CHECK(after.visit[0] == before.visit[0] && after.visit[2] == before.visit[2]);
    CHECK(after.visit[1] != 0 && after.visit[1] != before.visit[1]);

    turn_off(4);
    wait_for_guests(2);
    turn_on(4);
}

/* Someone else on the computer who does not speak like this. */
static void test_strangers_get_nothing(void)
{
    const struct sockaddr_in address = {
        .sin_family = AF_INET, .sin_port = htons(sim_room_port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
    };
    ar_room_status_t room = status_of(HOST);
    char text[2];

    for (int size = 0; size <= 241; size += 241) {
        int stranger = socket(AF_INET, SOCK_STREAM, 0);
        uint8_t wrong_size = (uint8_t)size;
        CHECK(connect(stranger, (const struct sockaddr *)&address, sizeof(address)) == 0);
        CHECK(write(stranger, room.code, AR_ROOM_CODE_DIGITS) == AR_ROOM_CODE_DIGITS);
        wait_for_guests(3);
        CHECK(write(stranger, &wrong_size, 1) == 1);
        CHECK(silent(HOST));
        wait_for_guests(2);
        CHECK(read(stranger, text, 1) == 1 && text[0] == 'Y' && read(stranger, text, 1) == 0);
        close(stranger);
    }
    CHECK(say(1, 0, 80, 4) && hear(HOST, 80, 4) == 0);
}

static void test_the_host_goes_away(void)
{
    char old_code[AR_ROOM_CODE_DIGITS + 1];

    memcpy(old_code, status_of(HOST).code, sizeof(old_code));
    CHECK(say(HOST, 0, 90, 4));
    tell(HOST, (order_t){.action = DO_CLOSE});
    hear(1, 90, 4);
    wait_for(1, AR_ROOM_LOST);
    wait_for(3, AR_ROOM_LOST);
    CHECK(!say(1, 0, 0, 4));

    /* Another room has another code: who was in the old one stays out. */
    ar_room_status_t room = open_room();
    CHECK(strcmp(room.code, old_code) != 0);
    for (int i = 0; i < 5; i++) {
        tell(1, (order_t){.action = DO_STATUS, .pass_ms = 600});
        status_of(HOST);
        usleep(5000);
        CHECK(status_of(1).state == AR_ROOM_LOST && guests_in() == 0);
    }
    tell(1, (order_t){.action = DO_CLOSE});
    join(1, room.code);
    wait_for(1, AR_ROOM_JOINED);

    turn_off(HOST);
    wait_for(1, AR_ROOM_LOST);
    turn_on(HOST);
}

/* Someone who never reads cannot stop the host. */
static void test_a_stuck_guest_is_left_behind(void)
{
    ar_room_status_t room = open_room();
    int sent = 0;

    tell(1, (order_t){.action = DO_CLOSE});
    join(1, room.code);
    wait_for(1, AR_ROOM_JOINED);
    while (sent < 100000 && say(HOST, 0, 0, AR_ROOM_MESSAGE_MAX)) sent++;
    CHECK(sent > 0 && sent < 100000 && guests_in() == 0);
}

/* This process plays a real board: it answers first, never sees the code, and
 * both sides say something every second. */
static void test_a_guest_of_a_real_board(void)
{
    struct sockaddr_in address = {.sin_family = AF_INET, .sin_port = htons(sim_room_port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    const int yes = 1;
    const uint8_t words[] = {0, 3, 7, 8, 9, 0, 0, 2, 5, 6, 0};
    uint8_t heard[8];

    turn_off(HOST);
    turn_off(1);
    sim_room_board = htonl(INADDR_LOOPBACK);
    turn_on(1);
    join(1, "12345678");
    CHECK(status_of(1).state == AR_ROOM_NOT_FOUND);

    int door = socket(AF_INET, SOCK_STREAM, 0);
    CHECK(setsockopt(door, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) == 0);
    CHECK(bind(door, (const struct sockaddr *)&address, sizeof(address)) == 0 && listen(door, 1) == 0);

    join(1, "12345678");
    int guest = accept(door, NULL, NULL);
    CHECK(guest >= 0 && status_of(1).state == AR_ROOM_JOINING);
    CHECK(write(guest, "F", 1) == 1);
    wait_for(1, AR_ROOM_FULL);
    close(guest);

    join(1, "12345678");
    guest = accept(door, NULL, NULL);
    CHECK(guest >= 0 && write(guest, "Y", 1) == 1);
    wait_for(1, AR_ROOM_JOINED);
    CHECK(write(guest, words, sizeof(words)) == sizeof(words));
    CHECK(hear(1, 7, 3) == 0 && hear(1, 5, 2) == 0 && silent(1));
    CHECK(say(1, 0, 40, 2));
    CHECK(read(guest, heard, 3) == 3 && heard[0] == 2 && heard[1] == 40 && heard[2] == 41);  /* and no code before */
    tell(1, (order_t){.action = DO_STATUS, .pass_ms = 1000});
    CHECK(read(guest, heard, 1) == 1 && heard[0] == 0);

    /* Silent for too long: calls again by itself. */
    tell(1, (order_t){.action = DO_STATUS, .pass_ms = 3500});
    CHECK(status_of(1).state == AR_ROOM_LOST);
    close(guest);
    tell(1, (order_t){.action = DO_STATUS, .pass_ms = 600});
    guest = accept(door, NULL, NULL);
    CHECK(guest >= 0 && write(guest, "Y", 1) == 1);
    wait_for(1, AR_ROOM_JOINED);

    close(guest);
    close(door);
    turn_off(1);
    sim_room_board = 0;
    turn_on(1);
    turn_on(HOST);
}

int main(void)
{
    signal(SIGPIPE, SIG_IGN);
    sim_room_port = (uint16_t)(20000 + getpid() % 20000);  /* two tests may run at once */
    for (int i = 0; i < DEVICES; i++) turn_on(i);
    test_only_the_code_lets_in();
    test_messages_arrive_whole_and_in_order();
    test_room_for_four();
    test_a_place_changes_hands();
    test_strangers_get_nothing();
    test_the_host_goes_away();
    test_a_stuck_guest_is_left_behind();
    test_a_guest_of_a_real_board();
    for (int i = 0; i < DEVICES; i++) turn_off(i);
    puts("all room tests passed");
    return 0;
}
