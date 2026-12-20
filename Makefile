CC ?= cc
CPPFLAGS ?= -Isrc
CFLAGS ?= -std=c11 -O2 -g -Wall -Wextra -Wpedantic
LDLIBS ?= -pthread
.PHONY: all clean test
all: bin/collector bin/loggen
bin:
	mkdir -p $@
bin/collector: src/main.c src/student.c src/provided.c src/lab.h | bin
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ src/main.c src/student.c src/provided.c $(LDLIBS)
bin/loggen: src/generator.c | bin
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)
bin/unit: tests/unit.c src/student.c src/provided.c src/lab.h | bin
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ tests/unit.c src/student.c src/provided.c $(LDLIBS)
test: all bin/unit
	./bin/unit
clean:
	rm -rf bin
