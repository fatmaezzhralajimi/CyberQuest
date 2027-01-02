CC     = gcc
CFLAGS = -Wall -Wextra -std=c99 -g

cyberquest: main.c
	$(CC) $(CFLAGS) main.c -o cyberquest

run: cyberquest
	./cyberquest

# Interface web : http://127.0.0.1:8080/ (Windows a besoin de la bibliothèque réseau ws2_32)
RESEAU = $(if $(findstring mingw,$(shell $(CC) -dumpmachine)),-lws2_32)

cyberquest_web: web.c main.c
	$(CC) $(CFLAGS) web.c -o cyberquest_web $(RESEAU)

web-run: cyberquest_web
	./cyberquest_web

test: main.c web.c test.c
	$(CC) $(CFLAGS) test.c -o test_cyberquest $(RESEAU)
	./test_cyberquest

clean:
	rm -f cyberquest cyberquest.exe cyberquest_web cyberquest_web.exe test_cyberquest test_cyberquest.exe
