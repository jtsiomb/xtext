PREFIX = /usr/local

obj = xtext.o
bin = xtext

CFLAGS = -g
LIBS = -lX11 -lXext

$(bin): $(obj)
	$(CC) -o $@ $(obj) $(LDFLAGS) $(LIBS)

.c.o:
	$(CC) -o $@ -c $< $(CFLAGS)

.PHONY: clean
clean:
	rm -f $(obj) $(bin)

.PHONY: install
install: $(bin)
	mkdir -p $(DESTDIR)$(PREFIX)/bin
	cp $(bin) $(DESTDIR)$(PREFIX)/bin/$(bin)

.PHONY: uninstall
uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(bin)
