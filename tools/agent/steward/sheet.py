"""sheet.py OUT.png < [{"png", "text", "box"}]: city pictures side by side, all cut to the same part of the map. Needs cairo.
box: the smallest and largest x - y, then x + y, of the tiles where something stands."""
import json, math, sys
import cairo
WIDTH, COLUMNS, BAR = 1000, 2, 34


def main():
    cities = json.load(sys.stdin)
    low = [min(c["box"][i] for c in cities) for i in (0, 2)]
    high = [max(c["box"][i] for c in cities) for i in (1, 3)]
    w, h = (high[0] - low[0]) * 30 + 200, (high[1] - low[1]) * 15 + 200     # a tile is 60 x 30 points in the game's picture
    f = WIDTH / w
    height = int(h * f) + BAR
    sheet = cairo.ImageSurface(cairo.FORMAT_RGB24, WIDTH * COLUMNS, height * math.ceil(len(cities) / COLUMNS))
    for i, city in enumerate(cities):
        shot, c = cairo.ImageSurface.create_from_png(city["png"]), cairo.Context(sheet)
        c.translate(i % COLUMNS * WIDTH, i // COLUMNS * height)
        c.rectangle(0, BAR, WIDTH - 4, height - BAR - 4)
        c.clip()
        c.translate(0, BAR)
        c.scale(f, f)
        c.set_source_surface(shot, -(shot.get_width() / 2 + low[0] * 30 - 100), -(low[1] * 15 - 70))
        c.get_source().set_filter(cairo.FILTER_BEST)
        c.paint()
        c.reset_clip()
        c.identity_matrix()
        c.set_source_rgb(1, 1, 1)
        c.select_font_face("DejaVu Sans")
        c.set_font_size(20)
        c.move_to(i % COLUMNS * WIDTH + 10, i // COLUMNS * height + 24)
        c.show_text(city["text"])
    sheet.write_to_png(sys.argv[1])


if __name__ == "__main__":
    main()
