#!/bin/bash
# do_all.sh

mkdir -p output
rm -Rf output/*

mkdir -p output_config
rm -Rf output_config/*

for all in do_*.py
do
  echo "[`date`] Working on <${all}>"
  ./${all} &
done

wait
