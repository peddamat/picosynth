# The serial console is bridged to the network and cannot tell that its client has gone, so an idle login ends after
# 10 minutes. SSH and ADB shells are left alone.
[ "$(tty)" = /dev/console ] && TMOUT=600
