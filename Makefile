# ArrudeiaOS
# Top-level Makefile for firmware and simulator targets

-include config.mk

# Default paths if config.mk not present
MAKE ?= make

# ---- Arduino CLI ----
# ARDUINO_CLI is set by config.mk (defaults to 'arduino-cli' in PATH)
# Pin the newest published versions that this tree compiles against.
# esp-lib-utils stays at 0.2.3 because ESP32_Display_Panel 2.0.0 requires <0.3.0.
ESP32_CORE_VERSION := 4.0.0
LVGL_VERSION := 9.6.1
DISPLAY_PANEL_VERSION := 2.0.0
IO_EXPANDER_VERSION := 2.0.0
LIB_UTILS_VERSION := 0.2.3
FQBN        := esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,USBMode=hwcdc,CDCOnBoot=cdc,FlashMode=qio,PartitionScheme=custom
EXTRA_URLS  := https://espressif.github.io/arduino-esp32/package_esp32_index.json

.PHONY: help firmware firmware-flash firmware-deps check-arduino check-core \
        check-idf firmware-s31 firmware-s31-flash \
        os-test os-sim os-shots os-firmware os-flash \
        screenshot generate-matrix sim sim-gui sim-clean clean

help:
	@echo "ArrudeiaOS platform (firmware/):"
	@echo "  make os-sim                        - Open the desktop simulator (needs SDL2)"
	@echo "  make os-test                       - Run the platform tests"
	@echo "  make os-shots                      - Save one image per screen"
	@echo "  make os-firmware                   - Compile for the JC3636F118 (via ESP-IDF)"
	@echo "  make os-flash PORT=/dev/cu.usbmodem101 - Compile and flash"
	@echo ""
	@echo "Magic counter for ESP32-S3 (via arduino-cli):"
	@echo "  make firmware-deps                 - Install Arduino cores and libraries"
	@echo "  make firmware                      - Compile firmware for ESP32-S3"
	@echo "  make firmware-flash PORT=/dev/ttyACM0 - Flash firmware to device"
	@echo ""
	@echo "Magic counter prototype on the JC3636F118 (via ESP-IDF):"
	@echo "  make firmware-s31                  - Compile"
	@echo "  make firmware-s31-flash PORT=/dev/cu.usbmodem101 - Compile and flash"
	@echo ""
	@echo "Screenshots (headless simulator):"
	@echo "  make screenshot                    - Screenshot main screen"
	@echo "  make screenshot ARGS=\"--screen 4p\" - Screenshot specific screen"
	@echo "  make generate-matrix               - Generate full screenshot matrix"
	@echo ""
	@echo "  make help                          - Show this message"
	@echo ""
	@echo "Interactive Simulator (PC):"
	@echo "  make sim                           - Build and run interactive SDL2 simulator"
	@echo "  make sim-gui                       - (alias for make sim)"
	@echo ""
	@echo "Interactive Simulator (Web):"
	@echo "  make sim-web-build                 - Build WASM simulator (requires Emscripten)"
	@echo "  make sim-web-run                   - Run Web simulator in browser (requires Python)"
	@echo ""
	@echo "Run sim/arrudeia_sim --help for all screenshot CLI options"
	@echo ""

# ---- Firmware targets ----

check-arduino:
	@if [ -z "$(ARDUINO_CLI)" ]; then \
		echo "Error: arduino-cli not found in PATH"; \
		echo "Install it from: https://docs.arduino.cc/arduino-cli/installation/"; \
		exit 1; \
	fi

check-core: check-arduino
	@installed="$$($(ARDUINO_CLI) core list | awk '$$1 == "esp32:esp32" { print $$2 }')"; \
	if [ "$$installed" != "$(ESP32_CORE_VERSION)" ]; then \
		echo "Error: esp32:esp32 $${installed:-not installed} is installed; this tree requires $(ESP32_CORE_VERSION)."; \
		echo "Run: make firmware-deps"; \
		exit 1; \
	fi

firmware-deps: check-arduino
	$(ARDUINO_CLI) core update-index --additional-urls $(EXTRA_URLS)
	$(ARDUINO_CLI) core install esp32:esp32@$(ESP32_CORE_VERSION) --additional-urls $(EXTRA_URLS)
	$(ARDUINO_CLI) lib update-index
	$(ARDUINO_CLI) lib install lvgl@$(LVGL_VERSION)
	$(ARDUINO_CLI) lib install ESP32_Display_Panel@$(DISPLAY_PANEL_VERSION)
	$(ARDUINO_CLI) lib install ESP32_IO_Expander@$(IO_EXPANDER_VERSION)
	$(ARDUINO_CLI) lib install esp-lib-utils@$(LIB_UTILS_VERSION)

firmware: check-core
	$(ARDUINO_CLI) compile --fqbn "$(FQBN)" arrudeia

firmware-flash: check-core
	@if [ -z "$(PORT)" ]; then \
		echo "Error: specify PORT, e.g. make firmware-flash PORT=/dev/ttyACM0"; \
		echo "Available ports:"; \
		$(ARDUINO_CLI) board list; \
		exit 1; \
	fi
	$(ARDUINO_CLI) upload --fqbn "$(FQBN)" -p $(PORT) arrudeia

# ---- ESP32-S31 board JC3636F118 (ESP-IDF >= 6.1, see idf/jc3636f118/README.md) ----

S31_DIR := idf/jc3636f118
IDF_PY  = python "$$IDF_PATH/tools/idf.py" --preview -C $(S31_DIR)

check-idf:
	@if [ -z "$$IDF_PATH" ]; then \
		echo "Error: ESP-IDF is not active in this shell. See $(S31_DIR)/README.md"; \
		exit 1; \
	fi

firmware-s31: check-idf
	$(IDF_PY) build
	python3 scripts/check_firmware_elf.py $(S31_DIR)/build/arrudeia_f118.elf

firmware-s31-flash: firmware-s31
	@if [ -z "$(PORT)" ]; then \
		echo "Error: specify PORT, e.g. make firmware-s31-flash PORT=/dev/cu.usbmodem101"; \
		exit 1; \
	fi
	$(IDF_PY) -p $(PORT) flash

# ---- ArrudeiaOS platform (see firmware/README.md) ----

OS_DIR   := firmware
OS_BUILD := $(OS_DIR)/build-sim
OS_IDF    = python "$$IDF_PATH/tools/idf.py" --preview -C $(OS_DIR)

$(OS_BUILD)/CMakeCache.txt:
	cmake -S $(OS_DIR)/simulator -B $(OS_BUILD)

os-test: $(OS_BUILD)/CMakeCache.txt
	cmake --build $(OS_BUILD) --parallel --target platform_tests room_tests
	$(OS_BUILD)/room_tests
	$(OS_BUILD)/platform_tests

os-sim: $(OS_BUILD)/CMakeCache.txt
	cmake --build $(OS_BUILD) --parallel --target arrudeia_studio
	$(OS_BUILD)/arrudeia_studio

os-shots: $(OS_BUILD)/CMakeCache.txt
	cmake --build $(OS_BUILD) --parallel --target arrudeia_studio
	mkdir -p $(OS_BUILD)/shots
	$(OS_BUILD)/arrudeia_studio --shots $(OS_BUILD)/shots
	$(OS_BUILD)/arrudeia_studio --full --shots $(OS_BUILD)/shots
	$(OS_BUILD)/arrudeia_studio --safe --shots $(OS_BUILD)/shots
	$(OS_BUILD)/arrudeia_studio --updated --shots $(OS_BUILD)/shots

os-firmware: check-idf
	$(OS_IDF) build
	python3 scripts/check_firmware_elf.py $(OS_DIR)/build/arrudeia_os.elf

os-flash: os-firmware
	@if [ -z "$(PORT)" ]; then \
		echo "Error: specify PORT, e.g. make os-flash PORT=/dev/cu.usbmodem101"; \
		exit 1; \
	fi
	$(OS_IDF) -p $(PORT) flash

# ---- Simulator targets (delegate to sim/) ----

sim:
	$(MAKE) -C sim gui

sim-gui: sim

sim-web-build:
	$(MAKE) -C sim web

sim-web-run:
	@echo "[INFO] Avvio server web locale..."
	@echo "[INFO] Premi Ctrl+C per fermare il server."
	$(PYTHON) -m http.server 8000 --directory .

screenshot:
	$(MAKE) -C sim screenshot ARGS="$(ARGS)"

generate-matrix:
	$(MAKE) -C sim generate-matrix

sim-clean:
	$(MAKE) -C sim clean

clean: sim-clean
