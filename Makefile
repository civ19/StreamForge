IDF = idf.py
PORT_MASTER ?= COM5
PORT_SLAVE ?= COM7

MASTER_DIR = spi_master
SLAVE_DIR = spi_slave
TEST_DIR = test_app
TEST_TARGET ?= $(PORT_MASTER)

.PHONY: monitor-slave monitor-master monitor-test flash-master flash-slave flash-test build-master build-slave build-test build clean-master clean-slave clean-test clean


#overarching targets involving both master and slave
all: build

build: build-master build-slave build-test

clean: clean-master clean-slave clean-test

#spi master
monitor-master: 
	$(IDF) -C $(MASTER_DIR) -p $(PORT_MASTER) flash monitor

flash-master:
	$(IDF) -C $(MASTER_DIR) -p $(PORT_MASTER) flash

clean-master:
	$(IDF) -C $(MASTER_DIR) clean

build-master:
	$(IDF) -C $(MASTER_DIR) build


#spi slave
monitor-slave: 
	$(IDF) -C $(SLAVE_DIR) -p $(PORT_SLAVE) flash monitor

flash-slave:
	$(IDF) -C $(SLAVE_DIR) -p $(PORT_SLAVE) flash

clean-slave:
	$(IDF) -C $(SLAVE_DIR) clean 

build-slave: 
	$(IDF) -C $(SLAVE_DIR) build


#streamforge test targets. 
monitor-test: 
	$(IDF) -C $(TEST_DIR) -p $(TEST_TARGET) flash monitor

flash-test:
	$(IDF) -C $(TEST_DIR) -p $(TEST_TARGET) flash

clean-test:
	$(IDF) -C $(TEST_DIR) clean 

build-test: 
	$(IDF) -C $(TEST_DIR) build

