/*
xtext - an X program for displaying shaped text banners
Copyright (c) 2026  John Tsiombikas <nuclear@mutantstargoat.com>

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/extensions/shape.h>

typedef struct {
	unsigned long flags;
	unsigned long functions;
	unsigned long decorations;
	long inputMode;
	unsigned long status;
} PropMwmHints;

#define PROP_MWM_HINTS_ELEMENTS		5
#define MWM_HINTS_DECORATIONS		2

Display *dpy;
int scr;
Window rootwin, win;
Atom xa_wm_proto, xa_wm_delwin, xa_mwm_hints;
GC gc, gcmask;
Colormap cmap;
XFontStruct *font;
int shape_ev_base, shape_err_base;
Pixmap mask;
const char *fontspec = "-*-helvetica-bold-r-normal-*-34-*-*-*-*-*-*-*";
const char *colorstr, *shadcolstr;

int win_width, win_height, win_x, win_y;
int shape_pending, shape_dirty;

#define MAX_TEXT_SIZE	512
char textbuf[MAX_TEXT_SIZE];
int cur, len;

XColor textcolor, shadowcolor;
int shadow;


void update(void);
int proc_event(XEvent *ev);
const char *parse_font(char *fontstr);
int parse_color(XColor *col, const char *str);
int parse_args(int argc, char **argv);

enum {XPOINTS = 1, XLINES, XTRIANGLES, XQUADS, XLINESTRIP, XPOLYGON, XPOLYCONCAVE};

void x_begin(int xprim);
void x_end(void);
void x_vertex(int x, int y);


int main(int argc, char **argv)
{
	XSetWindowAttributes xattr;
	XTextProperty txprop;
	unsigned int xattr_mask, evmask;
	XEvent ev;
	static const char *title = "xtext";
	PropMwmHints mwmhints;

	if(parse_args(argc, argv) == -1) {
		return 1;
	}

	if(!(dpy = XOpenDisplay(0))) {
		fprintf(stderr, "failed to connect to the X server\n");
		return 1;
	}
	scr = DefaultScreen(dpy);
	rootwin = RootWindow(dpy, scr);
	xa_wm_proto = XInternAtom(dpy, "WM_PROTOCOLS", False);
	xa_wm_delwin = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
	xa_mwm_hints = XInternAtom(dpy, "_MOTIF_WM_HINTS", False);

	if(!XShapeQueryExtension(dpy, &shape_ev_base, &shape_err_base)) {
		fprintf(stderr, "X server doesn't support the shape extension\n");
		XCloseDisplay(dpy);
		return 1;
	}

	xattr.background_pixel = BlackPixel(dpy, scr);
	xattr.colormap = cmap = DefaultColormap(dpy, scr);
	xattr_mask = CWBackPixel | CWColormap;

	if(!(win = XCreateWindow(dpy, rootwin, 0, 0, 64, 64, 0, CopyFromParent, InputOutput,
					CopyFromParent, xattr_mask, &xattr))) {
		fprintf(stderr, "failed to create window\n");
		XCloseDisplay(dpy);
		return 1;
	}
	evmask = StructureNotifyMask | ExposureMask | KeyPressMask | ButtonPressMask |
		ButtonReleaseMask | Button1MotionMask;
	XSelectInput(dpy, win, evmask);
	XShapeSelectInput(dpy, win, ShapeNotifyMask);

	if(XStringListToTextProperty((char**)&title, 1, &txprop)) {
		XSetWMName(dpy, win, &txprop);
		XSetWMIconName(dpy, win, &txprop);
	}
	XSetWMProtocols(dpy, win, &xa_wm_delwin, 1);

	memset(&mwmhints, 0, sizeof mwmhints);
	mwmhints.flags = MWM_HINTS_DECORATIONS;
	XChangeProperty(dpy, win, xa_mwm_hints, xa_mwm_hints, 32, PropModeReplace,
			(unsigned char*)&mwmhints, PROP_MWM_HINTS_ELEMENTS);

	gc = XCreateGC(dpy, win, 0, 0);

	if((font = XLoadQueryFont(dpy, fontspec))) {
		XSetFont(dpy, gc, font->fid);
	} else {
		fprintf(stderr, "failed to load font: %s\n", fontspec);
		font = XQueryFont(dpy, XGContextFromGC(gc));
	}

	if(colorstr) {
		if(parse_color(&textcolor, colorstr) == -1) {
			fprintf(stderr, "no such color: %s\n", colorstr);
			goto end;
		}
		XAllocColor(dpy, cmap, &textcolor);
	} else {
		textcolor.pixel = WhitePixel(dpy, scr);
	}
	if(shadcolstr) {
		if(parse_color(&shadowcolor, shadcolstr) == -1) {
			fprintf(stderr, "no such color: %s\n", shadcolstr);
			goto end;
		}
		XAllocColor(dpy, cmap, &shadowcolor);
	} else {
		shadowcolor.pixel = BlackPixel(dpy, scr);
	}

	if(len) update();

	XMapWindow(dpy, win);

	do {
		XNextEvent(dpy, &ev);
	} while(proc_event(&ev) == 0);

end:
	XCloseDisplay(dpy);
	return 0;
}

void draw(void)
{
	int baseline, abs_shadow;
	int textx, shadx;

	if(len) {
		if(!mask) {
			if(!(mask = XCreatePixmap(dpy, rootwin, win_width, win_height, 1))) {
				fprintf(stderr, "failed to create pixmap\n");
				return;
			}
			if(!gcmask) {
				gcmask = XCreateGC(dpy, mask, 0, 0);
				XSetBackground(dpy, gcmask, 0);
				XSetFont(dpy, gcmask, font->fid);
			}
		}

		if(shadow) {
			if(shadow < 0) {
				abs_shadow = -shadow;
				textx = abs_shadow;
				shadx = 0;
			} else {
				abs_shadow = shadow;
				textx = 0;
				shadx = shadow;
			}

			baseline = win_height - font->descent - abs_shadow;
		} else {
			textx = 0;
			baseline = win_height - font->descent;
		}

		if(!shadow) {
			XSetForeground(dpy, gc, textcolor.pixel);
			XFillRectangle(dpy, win, gc, 0, 0, win_width, win_height);
		} else {
			XSetForeground(dpy, gc, shadowcolor.pixel);
			XFillRectangle(dpy, win, gc, 0, 0, win_width, win_height);
			XSetForeground(dpy, gc, textcolor.pixel);
			XDrawString(dpy, win, gc, textx, baseline, textbuf, len);
		}

		if(shape_dirty) {
			textbuf[len] = 0;
			XSetForeground(dpy, gcmask, 0);
			XFillRectangle(dpy, mask, gcmask, 0, 0, win_width, win_height);
			XSetForeground(dpy, gcmask, 1);

			XDrawString(dpy, mask, gcmask, textx, baseline, textbuf, len);
			if(shadow) {
				XDrawString(dpy, mask, gcmask, shadx, baseline + abs_shadow, textbuf, len);
			}
			XSync(dpy, False);

			XShapeCombineMask(dpy, win, ShapeBounding, 0, 0, mask, ShapeSet);
			shape_pending = 1;
			shape_dirty = 0;
		}
	} else {
		XSetForeground(dpy, gc, shadowcolor.pixel);
		XFillRectangle(dpy, win, gc, 0, 0, win_width, win_height);
		XSetForeground(dpy, gc, textcolor.pixel);

		x_begin(XQUADS);
		x_vertex(0, 0);
		x_vertex(win_width - 5, win_height);
		x_vertex(win_width, win_height);
		x_vertex(5, 0);
		x_vertex(0, win_height);
		x_vertex(5, win_height);
		x_vertex(win_width, 0);
		x_vertex(win_width - 5, 0);
		x_end();

		if(shape_dirty) {
			XShapeCombineMask(dpy, win, ShapeBounding, 0, 0, None, ShapeSet);
			shape_dirty = 0;
		}
	}
}

void update(void)
{
	int width, height;
	int abs_shadow = abs(shadow);

	width = XTextWidth(font, textbuf, len) + abs_shadow;
	height = font->ascent + font->descent + abs_shadow;

	if(width <= abs_shadow) {
		width = 64;
	}

	if(width != win_width || height != win_height) {
		XResizeWindow(dpy, win, width, height);
		shape_dirty = 1;
	} else {
		XClearArea(dpy, win, 0, 0, 0, 0, True);
	}

	/*
	putchar('[');
	for(i=0; i<len; i++) {
		if(cur == i) putchar('|');
		putchar(textbuf[i]);
	}
	if(cur == len) putchar('|');
	fputs("]\n", stdout);
	*/
}

void insert(int c)
{
	if(len >= MAX_TEXT_SIZE) return;

	if(cur == len) {
		textbuf[cur++] = c;
	} else {
		memmove(textbuf + cur + 1, textbuf + cur, len - cur);
		textbuf[cur++] = c;
	}
	len++;

	update();
}

void delete_range(int rel)
{
	int start, end;

	if(rel < 0) {
		end = cur;
		start = cur + rel < 0 ? 0 : cur + rel;

		if(start == end) return;

		if(end != len) {
			memmove(textbuf + start, textbuf + end, len - end);
		}
		cur = start;
		len -= end - start;
	} else {
		start = cur;
		end = cur + rel > len ? len : cur + rel;

		if(start == end) return;

		memmove(textbuf + start, textbuf + end, len - end);
		len -= end - start;
	}

	update();
}

void delete(int rel)
{
	if(rel < 0) {
		/* backspace */
		if(cur == 0) return;
		delete_range(-1);
	} else {
		/* delete */
		if(cur == len) return;
		delete_range(1);
	}
}

void delete_word(int rel)
{
	int start;

	if(rel >= 0) return;

	start = cur;
	while(start > 0 && !isspace(textbuf[start])) {
		start--;
	}

	if(start != cur) {
		delete_range(start - cur);
	}
}

static Bool match_evmotion(Display *dpy, XEvent *ev, XPointer arg)
{
	return ev->type == MotionNotify;
}

int proc_event(XEvent *ev)
{
	int i, count;
	KeySym sym;
	char keybuf[64];
	static int prev_x, prev_y;

	switch(ev->type) {
	case ConfigureNotify:
		/*printf("ConfigureNotify[%c] x,y: %d,%d size: %dx%d\n", ev->xconfigure.send_event ? 'S' : ' ',
				ev->xconfigure.x, ev->xconfigure.y, ev->xconfigure.width, ev->xconfigure.height);*/
		if(ev->xconfigure.width != win_width || ev->xconfigure.height != win_height) {
			/* resize event */
			win_width = ev->xconfigure.width;
			win_height = ev->xconfigure.height;

			if(mask) {
				XFreePixmap(dpy, mask);
				mask = 0;
			}
		} else {
			/* move event */
			win_x = ev->xconfigure.x;
			win_y = ev->xconfigure.y;
		}
		break;

	case Expose:
		if(ev->xexpose.count > 0) break;
		draw();
		break;

	case ButtonPress:
		if(ev->xbutton.button == Button1) {
			prev_x = ev->xbutton.x_root;
			prev_y = ev->xbutton.y_root;
			XGrabPointer(dpy, win, False, ButtonReleaseMask | Button1MotionMask,
					GrabModeAsync, GrabModeAsync, None, None, CurrentTime);
		}
		break;

	case ButtonRelease:
		if(ev->xbutton.button == Button1) {
			XUngrabPointer(dpy, CurrentTime);
		}
		break;

	case MotionNotify:
		if(ev->xmotion.state & Button1MotionMask) {
			int dx = 0, dy = 0;

			do {
				dx += ev->xmotion.x_root - prev_x;
				dy += ev->xmotion.y_root - prev_y;
				prev_x = ev->xmotion.x_root;
				prev_y = ev->xmotion.y_root;
			} while(XCheckIfEvent(dpy, ev, match_evmotion, 0));

			/*printf("move: [%d,%d] %d,%d -> %d,%d\n", dx, dy, win_x, win_y, win_x + dx, win_y + dy);*/
			win_x += dx;
			win_y += dy;
			XMoveWindow(dpy, win, win_x, win_y);
		}
		break;

	case KeyPress:
		if((sym = XLookupKeysym(&ev->xkey, 0)) != NoSymbol) {
			switch(sym) {
			case XK_q:
			case XK_Q:
				if(ev->xkey.state & ControlMask) {
					return -1;
				}
				break;

			case XK_BackSpace:
				delete(-1);
				return 0;
			case XK_Delete:
				delete(0);
				return 0;

			case XK_Home:
				cur = 0;
				update();
				return 0;
			case XK_End:
				cur = len;
				update();
				return 0;

			case XK_Left:
				if(cur) {
					cur--;
					update();
				}
				return 0;
			case XK_Right:
				if(cur < len) {
					cur++;
					update();
				}
				return 0;

			case XK_w:
			case XK_W:
				if(ev->xkey.state & ControlMask) {
					delete_word(-1);
				}
				break;

			case XK_u:
			case XK_U:
				if(ev->xkey.state & ControlMask) {
					len = cur = 0;
					update();
				}
				break;

			default:
				break;
			}
		}

		if((count = XLookupString(&ev->xkey, keybuf, sizeof keybuf, &sym, 0))) {
			for(i=0; i<count; i++) {
				if(isprint(keybuf[i])) {
					insert(keybuf[i]);
				}
			}
		}
		break;

	case ClientMessage:
		if(ev->xclient.message_type == xa_wm_proto) {
			if(ev->xclient.data.l[0] == xa_wm_delwin) {
				return -1;
			}
		}
		break;

	default:
		if(ev->type == shape_ev_base + ShapeNotify) {
			shape_pending = 0;
			XClearArea(dpy, win, 0, 0, 0, 0, True);
		}
	}

	return 0;
}

const char *parse_font(char *fontstr)
{
	static char buf[256];
	char *name, *tok;
	int bold = 0;
	int italic = 0;
	int ptsz = 64;

	if(fontstr[0] == '-' || fontstr[0] == '*') {
		return fontstr;
	}

	if(!(name = strtok(fontstr, ":,"))) {
		return 0;
	}
	while((tok = strtok(0, ":, "))) {
		if(strcmp(tok, "b") == 0 || strcmp(tok, "bold") == 0) {
			bold = 1;
		} else if(strcmp(tok, "i") == 0 || strcmp(tok, "italic") == 0) {
			italic = 1;
		} else if(isdigit(tok[0])) {
			if((ptsz = atoi(tok)) <= 0) {
				fprintf(stderr, "invalid font point size: %s\n", tok);
				return 0;
			}
		} else {
			fprintf(stderr, "unknown font attribute: %s\n", tok);
			return 0;
		}
	}

	sprintf(buf, "-*-%s-%s-%s-normal-*-0-%d-*-*-*-*-*-*", name, bold ? "bold" : "*",
			italic ? "i" : "r", ptsz * 10);
	return buf;
}

int parse_color(XColor *col, const char *str)
{
	unsigned int r, g, b;

	if(*str == '#') str++;

	if(isxdigit(str[0]) && sscanf(str, "%2x%2x%2x", &r, &g, &b) == 3) {
		col->red = r | (r << 8);
		col->green = g | (g << 8);
		col->blue = b | (b << 8);
	} else {
		if(!XParseColor(dpy, cmap, str, col)) {
			return -1;
		}
	}
	return 0;
}

int parse_args(int argc, char **argv)
{
	int i;

	for(i=1; i<argc; i++) {
		if(strcmp(argv[i], "-font") == 0) {
			if(!argv[++i]) {
				fprintf(stderr, "-font must be followed by a font string\n");
				return -1;
			}
			if(!(fontspec = parse_font(argv[i]))) {
				fprintf(stderr, "failed to parse font string\n");
				return -1;
			}

		} else if(strcmp(argv[i], "-shadow") == 0) {
			if(!argv[++i] || (shadow = atoi(argv[i])) == 0) {
				fprintf(stderr, "-shadow must be followed by an offset\n");
				return -1;
			}

		} else if(strcmp(argv[i], "-color") == 0) {
			if(!argv[++i]) {
				fprintf(stderr, "-color must be followed by a color\n");
				return -1;
			}
			colorstr = argv[i];

		} else if(strcmp(argv[i], "-shadcol") == 0) {
			if(!argv[++i]) {
				fprintf(stderr, "-shadcol must be followed by a color\n");
				return -1;
			}
			shadcolstr = argv[i];

		} else {
			char *str;

			if(argv[i][0] == '-') {
				printf("Usage: %s [options] [text]\n", argv[0]);
				printf("Options:\n");
				printf(" -font <X font desc>\n");
				printf(" -font <font name>[:<size>:b:i]\n");
				printf(" -shadow <offset>\n");
				printf(" -color|-shadcol <X color name>\n");
				printf(" -color|-shadcol <html-style hex color>\n");
				printf(" -h|-help\n");
				if(strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "-help") == 0) {
					exit(0);
				}
				return -1;
			}

			if(len > 0 && len < MAX_TEXT_SIZE) {
				textbuf[len++] = ' ';
			}
			str = argv[i];
			while(*str && len < MAX_TEXT_SIZE) {
				textbuf[len++] = *str++;
			}
			cur = len;
		}
	}

	return 0;
}


static int prim;
static int nverts;
static XPoint verts[128];

void x_begin(int xprim)
{
	prim = xprim;
	nverts = 0;
}

void x_end(void)
{
	XPoint *vptr;

	if(!nverts) return;

	switch(prim) {
	case XPOINTS:
		XDrawPoints(dpy, win, gc, verts, nverts, CoordModeOrigin);
		break;

	case XLINES:
		XDrawSegments(dpy, win, gc, (XSegment*)verts, nverts / 2);
		break;

	case XLINESTRIP:
		XDrawLines(dpy, win, gc, verts, nverts, CoordModeOrigin);
		break;

	case XTRIANGLES:
	case XQUADS:
		vptr = verts;
		while(nverts >= prim) {
			XFillPolygon(dpy, win, gc, vptr, prim, Convex, CoordModeOrigin);
			vptr += prim;
			nverts -= prim;
		}
		break;

	case XPOLYGON:
		XFillPolygon(dpy, win, gc, verts, nverts, Convex, CoordModeOrigin);
		break;

	case XPOLYCONCAVE:
		XFillPolygon(dpy, win, gc, verts, nverts, Nonconvex, CoordModeOrigin);
		break;

	default:
		break;
	}

	nverts = 0;
}

void x_vertex(int x, int y)
{
	if(nverts >= sizeof verts) {
		x_end();
	}

	verts[nverts].x = x;
	verts[nverts++].y = y;
}
