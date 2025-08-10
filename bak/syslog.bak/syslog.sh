#!/usr/bin/env bash

set -e
cat /etc/syslog-ng/syslog-ng.conf
exec syslog-ng -F -v
