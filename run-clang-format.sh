#!/usr/bin/env bash

shopt -s extglob nullglob

# glob all files except fsshell.c (clang-format breaks include order)
files=(!("fsshell.c"))

# filter out any files that aren't .c or .h
fmt=()
for f in "${files[@]}"; do
	if [[ $f == *.c || $f == *.h ]]; then
		fmt+=("$f")
	fi
done

# finally, run clang-format on all source/header files
if (( ${#fmt[@]} )); then
	clang-format -i "${fmt[@]}"
fi
