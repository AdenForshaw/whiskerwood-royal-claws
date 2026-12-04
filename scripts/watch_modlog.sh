#!/usr/bin/env bash
LOG_FILE="$HOME/Library/Application Support/Epic/Whiskerwood/Saved/logs/modlog.txt"
echo "Watching Whiskerwood modlog: $LOG_FILE"
echo "Press Ctrl+C to stop."
echo "----------------------------------------"
tail -n 40 -f "$LOG_FILE"
