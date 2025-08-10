#!/usr/bin/env bash

# xxx absolutely no error checking

make
# TODO: if make rets an error code, immediately make clean
make run

#./test.sh > hexdump
