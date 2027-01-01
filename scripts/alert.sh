#!/bin/sh

ID="$1"
NUME="$2"
MOTIV="$3"
MESAJ="$(date '+%Y-%m-%d %H:%M:%S') Task $ID ($NUME): $MOTIV"

echo "$MESAJ" >> alerts_shell.log

if command -v notify-send > /dev/null 2>&1; then
    notify-send "Task Scheduler" "$MESAJ" 2> /dev/null
fi

if [ -n "$ALERT_EMAIL" ] && command -v mail > /dev/null 2>&1; then
    echo "$MESAJ" | mail -s "Alerta Task Scheduler: task $ID" "$ALERT_EMAIL"
fi
