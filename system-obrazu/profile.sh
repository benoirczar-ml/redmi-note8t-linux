# first interactive login as root: WiFi, time zone, charge limit
if [ "$(id -u)" = 0 ] && [ ! -e /var/lib/willow/setup-done ] && [ -t 0 ] && [ -t 1 ]; then /usr/local/bin/willow-setup; fi
