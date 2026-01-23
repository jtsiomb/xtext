xtext
=====
Xtext is a simple X utility for displaying shaped text banners.

![xtext shot](http://nuclear.mutantstargoat.com/sw/misc/xtext_shadow.png)

Usage
-----
You can start with some initial text from the command line, or start with a
blank window. In both cases if the text window has focus, you can type and edit
the text, and the display is updated automatically. Hit ctrl-q to quit.

### Examples

Display "hello world" in red text:

    xtext -color red 'hello world'

Use the times scalable 80pt font:

    xtext -font '-*-times-bold-r-*-*-0-800-*-*-*-*-*-*' FooBar

Or the same with a simpler heuristic font description:

    xtext -font times:b:80 FooBar

Drop shadow, 8 pixels offset from the main text, using html-style hex color:

    xtext -font helvetica:b:80 -color skyblue -shadow 8 -shadcol 661155 FooBar

License
-------
Copyright (C) 2026  John Tsiombikas <nuclear@mutantstargoat.com>

Xtext is Free Software. Feel free to use, modify and/or redistribute it under
the terms of the GNU General Public License version 3, or at your option any
later version published by the Free Software Foundation.
See COPYING for details.
