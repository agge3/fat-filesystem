ROOTNAME=fsshell
FOPTION=
RUNOPTIONS=SampleVolume 10000000 512
CC=gcc

# different common compile options we run for extra debug coverage
#CFLAGS=-Wall -Wextra -Wshadow -fsanitize=address -g -I.
#CFLAGS=-Wall -Wextra -Wshadow -fsanitize=address -g -I. -fno-diagnostics-color

# default C flags
CFLAGS=-g -I.

LIBS =pthread
DEPS = 

# Add any additional objects to this list
# Line-break with `\` to carry on to the next line.
ADDOBJ= fsInit.o api.o fat.o rootfs.o vcb.o test.o freespace.o path.o mfs.o	\
	b_io.o

ARCH = $(shell uname -m)

ifeq ($(ARCH), aarch64)
	ARCHOBJ=external/fsLowM1.o
else
	ARCHOBJ=external/fsLow.o
endif

OBJ = $(ROOTNAME)$(FOPTION).o $(ADDOBJ) $(ARCHOBJ)

%.o: %.c $(DEPS)
	$(CC) -c -o $@ $< $(CFLAGS) 

$(ROOTNAME)$(FOPTION): $(OBJ)
	$(CC) -o $@ $^ $(CFLAGS) -lm -l readline -l $(LIBS)

clean:
	rm $(ROOTNAME)$(FOPTION).o $(ADDOBJ) $(ROOTNAME)$(FOPTION)

run: $(ROOTNAME)$(FOPTION)
	./$(ROOTNAME)$(FOPTION) $(RUNOPTIONS)

vrun: $(ROOTNAME)$(FOPTION)
	valgrind ./$(ROOTNAME)$(FOPTION) $(RUNOPTIONS)

# Doxygen
# Heavily ported from CMake, so maybe idiosyncratic.
# XXX Tends to break the make target, so just uncomment and `make doc` when
# client wants to build doc.
#DOXYGEN := $(shell which doxygen)
#DOXYGEN_IN := config/Doxyfile.in
#DOXYGEN_OUT := doc/Doxyfile
#
#.PHONY: doc check_doxygen
#
#doc: check_doxygen $(DOXYGEN_OUT)
#	@echo "Generating API documentation with Doxygen"
#	@mkdir -p doc
#	@cd doc && $(DOXYGEN) Doxyfile
#
#check_doxygen:
#ifndef DOXYGEN
#	$(error "Doxygen needs to be installed to generated doxygen documentation")
#endif
#
#$(DOXYGEN_OUT): $(DOXYGEN_IN)
#	@echo "Doxygen build started"
#	@mkdir -p doc
#	@cp $(DOXYGEN_IN) $(DOXYGEN_OUT)
