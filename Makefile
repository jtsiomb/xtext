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
