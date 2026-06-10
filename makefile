CC = gcc
CFLAGS = -Wall -Wextra -g

SRCS = src/main.c
OBJS = $(SRCS:.c=.o)

http-server: $(OBJS)
	$(CC) $(CFLAGS) -o http-server.exe $(OBJS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

run: http-server
	clear && ./http-server.exe

clean:
	rm -f $(OBJS) http-server.exe