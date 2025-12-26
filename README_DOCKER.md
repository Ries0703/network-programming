# Docker Demo for Caro Online

Quickly spin up the Server and 2 Clients in a single command using Docker.

## Prerequisites
- Docker installed.

## 1. Build the Image
Run this command in the project root:
```bash
docker build -t carogame .
```

## 2. Run the Demo
Start the 3-terminal environment (Server + 2 Clients):
```bash
docker run -it --rm carogame
```
*Note: This launches a `tmux` session acting as 3 terminals.*

## 3. How to Use
- **Top Pane**: Server Logs.
- **Bottom Left**: Client A.
- **Bottom Right**: Client B.

**Navigation**:
- Click to focus a pane (if terminal supports mouse).
- Or use `Ctrl+b` then `Arrow Keys` to switch panes.

**Exit**:
- Type `quit` in clients.
- `Ctrl+C` in Server.
- Or `Ctrl+b` then `d` to detach.

## Using Docker Compose

Alternatively, you can use Docker Compose:

1.  **Build & Run:**
    ```bash
    docker compose run --rm app
    ```
    *(We use `run` instead of `up` to attach to the interactive terminal session properly)*

