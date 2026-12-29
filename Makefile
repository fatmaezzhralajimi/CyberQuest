CC     = gcc
CFLAGS = -Wall -Wextra -std=c99 -g

cyberquest: main.c
	$(CC) $(CFLAGS) main.c -o cyberquest

run: cyberquest
	./cyberquest

clean:
	rm -f cyberquest cyberquest.exe
