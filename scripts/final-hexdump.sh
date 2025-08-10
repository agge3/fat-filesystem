#!/usr/bin/env bash

path=$(pwd)
root="${path}"

"${root}/Hexdump/hexdump.linux" "${root}/SampleVolume" > "${root}/out"
