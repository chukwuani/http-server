CC = gcc
CFLAGS = -Wall -Wextra -g
LDLIBS = -lz

SRCS = main.c
OBJS = $(SRCS:.c=.o)

http-server: $(OBJS)
	$(CC) $(CFLAGS) -o http-server.exe $(OBJS) $(LDLIBS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

run: http-server
	./http-server.exe

clean:
	rm -f $(OBJS) http-server.exe