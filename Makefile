IDF_TOOLS_PATH      ?= C:\Espressif\tools
IDF_PATH            ?= C:\esp\v5.5.5\.espressif\v5.5.5\esp-idf
IDF_PYTHON_ENV_PATH ?= C:\Espressif\tools\python\v5.5.5\venv
IDF_PYTHON          ?= $(IDF_PYTHON_ENV_PATH)/Scripts/python.exe

export IDF_TOOLS_PATH
export IDF_PATH
export IDF_PYTHON_ENV_PATH
unexport IDF_TARGET

ifeq ($(wildcard $(IDF_PYTHON)),)
$(error IDF_PYTHON not found: $(IDF_PYTHON) — set IDF_PYTHON=... on the command line)
endif

# Extract PATH from idf_tools.py export (check=False so missing optional tools like riscv32-gdb don't abort)
IDF_ADD_PATHS := $(shell "$(IDF_PYTHON)" -c "import subprocess, sys; p = subprocess.run([sys.executable, r'$(IDF_PATH)/tools/idf_tools.py', 'export', '--format', 'key-value'], capture_output=True, text=True); print(next((l[5:].replace(';%PATH%', '').replace('%PATH%', '') for l in p.stdout.splitlines() if l.startswith('PATH=')), ''))")

export PATH := $(IDF_ADD_PATHS);$(PATH)

IDF = "$(IDF_PYTHON)" "$(IDF_PATH)/tools/idf.py"


BAUD_RATE ?= 460800


PORT_MASTER ?= COM7
PORT_SLAVE ?= COM5

MASTER_DIR = spi_master
SLAVE_DIR = spi_slave
TEST_DIR = test_app
TEST_TARGET ?= $(PORT_SLAVE)

MASTER_CHIP = esp32
SLAVE_CHIP = esp32s3

CAPTURE_FILE ?= trace.txt

.PHONY: mon-slave mon-master mon-test flash-master flash-slave flash-test build-master build-slave build-test build clean-master clean-slave clean-test clean
.PHONY: sweep-ki sweep-vel intern test-bench menu-master menu-slave menu-test log-slave

#overarching targets involving both master and slave
all: build

build: build-master build-slave build-test

clean: clean-master clean-slave clean-test

export PYTHONUNBUFFERED := 1

#log captures
capture-slave:
	"$(IDF_PYTHON)" sim/capture.py $(PORT_SLAVE) $(BAUD_RATE) $(CAPTURE_FILE)


capture-master:
	$(IDF) -C $(MASTER_DIR) -p $(PORT_MASTER) monitor > $(CAPTURE_FILE)

trace:
	cd sim && python plot_hw_trace.py ..\$(CAPTURE_FILE)

trace-open:
	cmd /c start "" sim\hw_trace.png

benchmark:
	cd sim && python benchmark.py "$(abspath $(CAPTURE_FILE))"
hwm:
	powershell -NoProfile -Command "Select-String -Path trace.txt -Pattern 'hwm' | Select-Object -Last 5"

#sim
sweep-ki:
	cmd /c start "" sim\sweep_ki.png

sweep-vel:
	cmd /c start "" sim\velocity_sweep.png

intern:
	cmd /c start "" sim\internals.png

test-bench:
	cd sim && python bench.py 

set-targets:
	$(IDF) -C $(MASTER_DIR) set-target $(MASTER_CHIP)

#utility
menu-master:
	$(IDF) -C $(MASTER_DIR) menuconfig

menu-slave:
	$(IDF) -C $(SLAVE_DIR) menuconfig

menu-test:
	$(IDF) -C $(TEST_DIR) menuconfig
#spi master
mon-master: 
	$(IDF) -C $(MASTER_DIR) -p $(PORT_MASTER) flash monitor

flash-master:
	$(IDF) -C $(MASTER_DIR) -p $(PORT_MASTER) flash

clean-master:
	$(IDF) -C $(MASTER_DIR) clean

build-master:
	$(IDF) -C $(MASTER_DIR) build


#spi slave

log-slave: 
	make mon-slave 2>&1 | Tee-Object -FilePath trace.txt

mon-slave: 
	$(IDF) -C $(SLAVE_DIR) -p $(PORT_SLAVE) flash monitor

flash-slave:
	$(IDF) -C $(SLAVE_DIR) -p $(PORT_SLAVE) flash

clean-slave:
	$(IDF) -C $(SLAVE_DIR) clean 

build-slave: 
	$(IDF) -C $(SLAVE_DIR) build


#streamforge test targets. 
mon-test: 
	$(IDF) -C $(TEST_DIR) -p $(TEST_TARGET) flash monitor

flash-test:
	$(IDF) -C $(TEST_DIR) -p $(TEST_TARGET) flash

clean-test:
	$(IDF) -C $(TEST_DIR) clean 

build-test: 
	$(IDF) -C $(TEST_DIR) build

