#!/bin/bash

# Start a new tmux session named 'caro' detached
tmux new-session -d -s caro

# Pane 0: Server
tmux rename-window -t caro:0 'Caro Online'
tmux send-keys -t caro:0 './bin/server 8080' C-m

# Split window horizontally (Server on top, Clients below)
tmux split-window -v -t caro:0

# Pane 1 (Bottom): Client A
# Split bottom pane vertically for Client B
tmux split-window -h -t caro:0.1

# Select Pane 1 -> Client A
tmux send-keys -t caro:0.1 'sleep 1; ./bin/client 127.0.0.1 8080' C-m

# Select Pane 2 -> Client B
tmux send-keys -t caro:0.2 'sleep 1; ./bin/client 127.0.0.1 8080' C-m

# Select Pane 1 (Client A) to start with
tmux select-pane -t caro:0.1

# Attach to the session
tmux attach-session -t caro
