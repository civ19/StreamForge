IDF = idf.py
PORT_MASTER ?= COM7
PORT_SLAVE ?= COM5

MASTER_DIR = spi_master
SLAVE_DIR = spi_slave
TEST_DIR = test_app
TEST_TARGET ?= $(PORT_MASTER)

MASTER_CHIP = esp32
SLAVE_CHIP = esp32s3

.PHONY: mon-slave mon-master mon-test flash-master flash-slave flash-test build-master build-slave build-test build clean-master clean-slave clean-test clean
.PHONY: sweep-ki sweep-vel intern test-bench

#overarching targets involving both master and slave
all: build

build: build-master build-slave build-test

clean: clean-master clean-slave clean-test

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
	$(IDF) -C $(SLAVE_DIR) set-target $(SLAVE_CHIP)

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

