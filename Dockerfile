FROM ubuntu:24.04

# Install dependencies
RUN apt-get update && apt-get install -y \
    build-essential \
    tmux \
    && rm -rf /var/lib/apt/lists/*

# Set working directory
WORKDIR /app

# Copy source code
COPY . .

# Build the project
RUN make

# Add execution permission to scripts
RUN chmod +x start_demo.sh

# Default command
CMD ["./start_demo.sh"]
