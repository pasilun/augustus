"""governor_picture.py CITY.png OUT.png whole|X,Y X-YMIN,X-YMAX,X+YMIN,X+YMAX: a piece of the game's picture of a whole city, small enough to
show a model, with the map's x and y as thin lines. Needs cairo (the system's Python has it)."""
import sys
import cairo
WIDTH, MOST, NEAR = 1000, 700, (1600, 1000)      # points: the picture's width, its greatest height, and how much of the city a close look shows


def main():
    shot, (city, out, where, box) = cairo.ImageSurface.create_from_png(sys.argv[1]), sys.argv[1:]
    at = lambda x, y: (shot.get_width() / 2 + (x - y) * 30, (x + y) * 15 + 30)       # a tile's upper corner; it is 60 x 30 points
    if where == "whole":
        a, b, c, d = map(int, box.split(","))
        left, top, w, h, every = shot.get_width() / 2 + a * 30 - 100, c * 15 - 70, (b - a) * 30 + 200, (d - c) * 15 + 200, 20
    else:
        (x, y), (w, h), every = at(*map(int, where.split(","))), NEAR, 5
        left, top = x - w / 2, y - h / 2
    f = min(WIDTH / w, MOST / h)
    wide, high = int(w * f), int(h * f)
    sheet = cairo.ImageSurface(cairo.FORMAT_RGB24, wide, high)
    c = cairo.Context(sheet)
    c.scale(f, f)
    c.set_source_surface(shot, -left, -top)
    c.get_source().set_filter(cairo.FILTER_BEST)
    c.paint()
    c.identity_matrix()
    c.select_font_face("DejaVu Sans")
    c.set_font_size(13)
    for n in range(0, 171, every):
        for name, ends in (("x", (at(n, 0), at(n, 170))), ("y", (at(0, n), at(170, n)))):
            (x1, y1), (x2, y2) = [((x - left) * f, (y - top) * f) for x, y in ends]
            c.set_source_rgba(1, 1, 1, .35)
            c.set_line_width(1)
            c.move_to(x1, y1)
            c.line_to(x2, y2)
            c.stroke()
            inside = [(x1 + (x2 - x1) * i / 400, y1 + (y2 - y1) * i / 400) for i in range(401)]
            inside = [(x, y) for x, y in inside if 4 < x < wide - 36 and 14 < y < high - 4]
            if inside:                           # the number stands where the line enters: x along the right side, y along the left
                x, y = inside[0]
                c.set_source_rgba(0, 0, 0, .7)
                c.rectangle(x - 2, y - 12, 34, 15)
                c.fill()
                c.set_source_rgb(*((1, 1, .4) if name == "x" else (.5, .9, 1)))
                c.move_to(x, y)
                c.show_text("%s%d" % (name, n))
    sheet.write_to_png(out)


if __name__ == "__main__":
    main()
