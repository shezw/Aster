# Aster | Frozen controlled interaction sequences in CSS pixels | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
# Each checkpoint carries the visible text and the expected summary background.
BASE = (220, 230, 239)
WARM = (241, 214, 166)
OK = (176, 220, 204)


def click(t, x, y):
    return [(t, "down", x, y), (t + 30, "up", x, y)]


def journey(app):
    inputs = [(0, "move", 385, 215)]
    if app == "form":
        inputs += (
            click(330, 122, 108)
            + [(440, "text", "-East")]
            + click(730, 205, 108)
            + click(1280, 60, 108)
        )
        states = [
            (200, "form", "Dispatch instructions", BASE),
            (600, "typed", "Dispatch instructions", BASE),
            (1080, "receipt", "Ship to Kyoto-East", OK),
            (1600, "returned", "Dispatch instructions", BASE),
        ]
    elif app == "react":
        inputs += (
            [(350, "wheel", 67, 144, 64)] + click(910, 62, 140) + click(1390, 55, 109)
        )
        states = [
            (240, "list", "200 albums", BASE),
            (750, "scrolled", "200 albums", BASE),
            (1220, "album", "Playing Album 004", OK),
            (1710, "returned", "200 albums", BASE),
        ]
    elif app == "vue":
        inputs += (
            click(380, 64, 108)
            + click(820, 65, 147)
            + [(1320, "key", "Escape")]
            + click(1740, 55, 108)
        )
        states = [
            (220, "all", "3 builds", BASE),
            (660, "filtered", "2 active builds", OK),
            (1120, "dialog", "Build 42", None),
            (1530, "closed", "2 active builds", OK),
            (2050, "all-again", "3 builds", BASE),
        ]
    elif app == "hydrate":
        inputs += click(250, 72, 108) + [(380, "text", "Vega")] + click(950, 201, 108)
        states = [
            (170, "server", "Enter a station", BASE),
            (670, "retained", "Enter a station", BASE),
            (1270, "station", "Station: Vega", OK),
        ]
    elif app == "async":
        inputs += click(390, 64, 108) + click(590, 182, 108)
        states = [
            (220, "empty", "Select a city", BASE),
            (510, "pending", "Loading Oslo", WARM),
            (1110, "latest", "Bern 18 C", OK),
        ]
    else:
        inputs += [(570, "wheel", 62, 143, 96)] + click(1130, 62, 140)
        states = [
            (420, "feed", "24 readings", BASE),
            (900, "scrolled", "24 readings", BASE),
            (1450, "selected", "Selected Sample 005", OK),
        ]
    return inputs, states
