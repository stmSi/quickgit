#!/bin/bash
export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin"
gh auth login --hostname github.com --web --git-protocol https --skip-ssh-key && echo "Return to QuickGit and choose your new account. Click Refresh if needed."
