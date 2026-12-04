"""Draw the original Reimagined character atlas from the local roster."""
import argparse
import colorsys
import hashlib
import json
import math
import random
import re
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "content/visuals/reimagined"
CELL, GRID, SAMPLE, GUTTER = 192, 8, 3, 12
INK = "#192829"
BRASS = "#d8ad6b"

PLANT_SHAPES = (
    ("fern", ("fern", "palm", "bamboo", "vine", "leaf", "ivy", "kelp", "reed", "grass")),
    ("cap", ("shroom", "mushroom", "fungus", "lichen")),
    ("petals", ("flower", "bloom", "rose", "lily", "orchid", "daisy", "lotus", "tulip")),
    ("shell", ("nut", "shell", "guard", "armor", "cactus", "barrier", "enchance")),
    ("fruit", ("berry", "melon", "apple", "pear", "cherry", "fruit", "banana", "mango", "grape")),
    ("lantern", ("electric", "fire", "light", "flame", "sun", "torch", "laser", "ice", "frost")),
    ("spikes", ("bomb", "mine", "pepper", "spike", "thistle", "prickle")),
    ("pods", ("pea", "bean", "seed", "pod", "shoot", "lob")),
)
BOT_SHAPES = (
    ("wing", ("fly", "air_", "jet", "balloon", "bug", "airship", "pilot", "parrot", "bee", "dragon", "kite")),
    ("crawler", ("garg", "boss", "machine", "tank", "armor", "vehicle", "mech", "treadmill", "heavy")),
    ("diver", ("diver", "ocean", "atlantis", "pirate", "beach", "seagull", "fisher", "dolphin", "water")),
    ("roller", ("wheel", "roll", "skate", "cart", "surfer", "bike", "cannon", "car_")),
    ("hopper", ("imp", "jumper", "pogo", "rabbit", "weasel", "dog", "chicken", "shifter")),
    ("tower", ("flag", "wizard", "priest", "witch", "tower", "music", "mage", "torch", "king", "queen")),
)
WORLDS = {
    "egypt": .09, "pirate": .52, "west": .04, "future": .49, "dark": .74,
    "beach": .48, "iceage": .56, "lostcity": .19, "skycity": .58,
    "eighties": .88, "modern": .41, "atlantis": .53, "kungfu": .05,
    "kongfu": .05, "cowboy": .04, "sky": .58, "carnival": .93, "carnie": .93,
    "dino": .28, "heian": .63, "steam": .08, "fairy": .81, "chinesegarden": .15,
}

# Authored clockwork silhouettes for recognizable roster roles. The recipe's named motif
# controls the major geometry, with its own enamel and fittings instead of a family repaint.
PLANT_SIGNATURES = {
    "peashooter": ("nozzle", .38, 1, 7), "snowpea": ("prism", .55, 2, 5),
    "repeater": ("nozzle", .33, 2, -6), "threepeater": ("nozzle", .22, 3, 2),
    "sunflower": ("collector", .12, 9, 8), "twinsunflower": ("collector", .16, 6, -14),
    "sunshroom": ("cloche", .10, 3, 7), "puffshroom": ("cloche", .78, 2, -8),
    "doomshroom": ("cloche", .89, 1, 3), "moonflower": ("collector", .69, 5, -5),
    "wallnut": ("bulkhead", .07, 1, 1), "tallnut": ("bulkhead", .13, 3, -9),
    "potatomine": ("pressure", .09, 1, -8), "spikeweed": ("pressure", .32, 4, 2),
    "bonkchoy": ("gantry", .29, 2, -3), "cactus": ("gantry", .32, 3, -13),
    "torchwood": ("lantern", .02, 4, 7), "snapdragon": ("lantern", .07, 2, -4),
    "firefly": ("lantern", .15, 3, -8), "jalapeno": ("pressure", .996, 3, -5),
    "cherrybomb": ("pressure", .92, 2, 6), "melonpult": ("counterweight", .37, 3, 11),
    "wintermelon": ("counterweight", .57, 2, -5), "kernelpult": ("counterweight", .12, 1, 6),
    "magnetshroom": ("suspension", .73, 2, 8), "lilypad": ("float", .39, 4, -8),
    "tanglekelp": ("suspension", .48, 3, -7), "iceberg": ("prism", .52, 3, -9),
    "bowlingbulb": ("pressure", .56, 3, 3), "electricblueberry": ("suspension", .62, 4, -4),
    "blazeleaf": ("gantry", .06, 4, 3), "gardenia": ("collector", .93, 7, 4),
}

ZOMBIE_SIGNATURES = {
    "basic": ("courier", .53, 1, -1), "conehead": ("courier", .10, 2, 4),
    "buckethead": ("courier", .58, 3, 9), "pirate": ("sloop", .51, 1, -5),
    "beach": ("sloop", .44, 1, 6), "beach_surfer": ("sloop", .55, 3, 7),
    "beach_snorkel": ("sloop", .42, 2, -7), "beach_fisherman": ("gantry", .39, 1, 8),
    "beach_octopus": ("suspension", .77, 3, 5), "barrelroller": ("roller", .09, 2, 0),
    "dark": ("courier", .73, 2, -9), "dark_wizard": ("suspension", .66, 3, -6),
    "dark_juggler": ("gantry", .85, 3, -5), "dark_king": ("courier", .74, 4, 2),
    "cowboy": ("roller", .09, 1, 9), "cleopatra": ("courier", .12, 4, -8),
    "chicken": ("spring", .13, 1, -7), "chicken_farmer": ("gantry", .23, 4, 2),
    "carnie_cannon": ("roller", .90, 3, -2), "carnie_stiltwalker": ("gantry", .96, 2, 0),
    "dino": ("courier", .27, 1, 10), "dino_bully": ("bulkhead", .20, 3, -5),
    "air_missile_launcher": ("wing", .61, 3, 10), "egypt_gargantuar": ("bulkhead", .12, 4, -1),
    "future": ("wing", .56, 1, -3), "future_jetpack": ("wing", .47, 2, 0),
    "eighties_8bit": ("spring", .84, 3, 2), "disco_mech": ("roller", .91, 4, 7),
    "atlantis_armor1": ("bulkhead", .52, 2, 9), "atlantis_armor2": ("bulkhead", .60, 3, 6),
}


def read_json(path):
    return json.loads((ROOT / path).read_text(encoding="utf-8-sig"))


def roster():
    book = read_json("native/generated/metagame.json")["almanac"]
    plants = {p["id"]: p for p in read_json("content/plants.json")}
    entries = {}

    def add_reference(kind, value, world):
        if not isinstance(value, str) or not value:
            return
        if value.startswith("RTID(") and value.endswith(")"):
            value, _, table = value[5:-1].partition("@")
            if table not in ("PlantTypes", "ZombieTypes", "CreatureTypes"):
                return
        if value and value.replace("_", "").isalnum():
            entries.setdefault((kind, value), {"world": world})

    for kind, records in (("plant", book["plants"]), ("zombie", book["zombies"])):
        for entry in records:
            entries[kind, entry["id"]] = entry | plants.get(entry["id"], {}) if kind == "plant" else entry
    # Variant identities and level-only actors use the same style in battle.
    for kind, records in (("plant", plants.values()), ("zombie", read_json("content/zombies.json"))):
        for entry in records:
            entries.setdefault((kind, entry["id"]), entry)
    for entry in read_json("native/generated/plants_from_pack.json")["plants"]:
        entries.setdefault(("plant", entry["id"]), entry)
    bosses = read_json("native/generated/bosses_from_pack.json")["bosses"]
    for entry in bosses:
        identifier = entry["id"]
        entries["zombie", identifier] = entries.get(("zombie", identifier), {}) | entry | {
            "artRole": "boss", "world": (entry.get("spawn") or {}).get("world", ""),
        }
    for file in sorted((ROOT / "content/levels").glob("*.json")):
        level = read_json(file)
        world = level.get("world", "")
        for plant in level.get("deck") or []:
            if isinstance(plant, str) and plant:
                entries.setdefault(("plant", plant), {"world": world})
        for wave in level.get("waves") or []:
            for zombie in wave.get("zombies") or []:
                identifier = zombie.get("type")
                if isinstance(identifier, str) and identifier:
                    entries.setdefault(("zombie", identifier), {"world": world})
    for level_id, mechanics in read_json("native/generated/level_mechanics.json")["levels"].items():
        world = level_id.rsplit("_", 1)[0]
        for module, key in (("initialPlants", "placements"), ("protectThePlant", "plants"),
                            ("conveyor", "slots")):
            for row in (mechanics.get(module) or {}).get(key) or ():
                add_reference("plant", row.get("plant"), world)
        for change in (mechanics.get("conveyor") or {}).get("changes") or ():
            for row in change.get("add") or ():
                add_reference("plant", row.get("plant"), world)
        spawners = mechanics.get("spawners") or {}
        for kind in ("fish", "ground", "grid", "storm", "portal", "dino", "beach", "spider"):
            for row in spawners.get(kind) or ():
                for target in row.get("zombies") or ():
                    add_reference("zombie", target.get("type"), world)
        for row in spawners.get("spider") or ():
            add_reference("zombie", row.get("spiderZombieName"), world)
        for reference in (spawners.get("jittered") or {}).get("pool") or ():
            add_reference("zombie", reference, world)
    for level_id, preset in read_json("native/generated/vasebreaker.json")["levels"].items():
        world = level_id.rsplit("_", 1)[0]
        for row in preset.get("vases") or ():
            add_reference("plant", row.get("plantId"), world)
            add_reference("zombie", row.get("zombieId"), world)
        for card in preset.get("seedBank") or ():
            add_reference("plant", card.get("plantId"), world)
    for entry in bosses:
        world = entries["zombie", entry["id"]]["world"]
        for stage in entry["stages"]:
            for action in stage["actions"]:
                fields = action.get("fields") or {}
                add_reference("zombie", fields.get("SpawnZombieType"), world)
                for key in ("SpawnZombieTypes", "ZombieNames"):
                    for target in fields.get(key) or ():
                        value = target.get("TypeName") if isinstance(target, dict) else target
                        add_reference("zombie", value, world)
    for item in read_json("content/shop.json")["items"]:
        if item["item_type"] != "plant" and item.get("category") != "seeds":
            continue
        tail = item["id"].rsplit(".", 1)[-1].removeprefix("seed_")
        payload = item.get("payload", {}).get("plant_id")
        identifier = (payload if tail.isdecimal() and isinstance(payload, str) else tail).lower()
        if identifier:
            entries.setdefault(("plant", identifier), item)
    # The generated full rosters also cover types which only appear in optional encounters.
    for entry in read_json("native/generated/plant_playable.json")["rows"]:
        entries.setdefault(("plant", entry["id"]), entry)
    for entry in read_json("native/generated/armors_from_pack.json")["zombies"]:
        entries.setdefault(("zombie", entry["zombieId"]), {"zombieClass": entry["className"]})
    return entries


def color(hue, sat, light):
    return tuple(round(value * 255) for value in colorsys.hls_to_rgb(hue % 1, light, sat))


def find_shape(description, shapes, default):
    return next((name for name, words in shapes if any(word in description for word in words)), default)


class Drawing:
    def __init__(self):
        self.image = Image.new("RGBA", ((CELL + GUTTER * 2) * SAMPLE,) * 2)
        self.pen = ImageDraw.Draw(self.image)
        self.pivot = 96

    @staticmethod
    def coords(values):
        return tuple(round((value + GUTTER) * SAMPLE) for value in values)

    def oval(self, cx, cy, rx, ry, fill, line=INK, width=2.8):
        box = self.coords((cx-rx, cy-ry, cx+rx, cy+ry))
        self.pen.ellipse(box, fill, line, round(width * SAMPLE))

    def path(self, points, fill, line=INK, width=2.8):
        points = [self.coords(p) for p in points]
        self.pen.polygon(points, fill)
        if line:
            self.pen.line(points + points[:1], line, round(width * SAMPLE), joint="curve")

    def stroke(self, points, fill=INK, width=2):
        points = [self.coords(point) for point in points]
        self.pen.line(points, fill, round(width * SAMPLE), joint="curve")

    def box(self, x, y, w, h, fill, radius=6, line=INK, width=2.5):
        self.pen.rounded_rectangle(self.coords((x,y,x+w,y+h)), round(radius*SAMPLE),
                                   fill, line, round(width*SAMPLE))

    def radial(self, x, y, radii, rotation, fill, outline=INK):
        points = [(x + r*math.cos(rotation+i*math.tau/len(radii)),
                   y + r*math.sin(rotation+i*math.tau/len(radii))) for i,r in enumerate(radii)]
        self.path(points, fill, outline)

    def leaf(self, x, y, dx, dy, width, shade, side, vein):
        end = (x + dx, y + dy)
        length = math.hypot(dx, dy)
        px, py = width * -dy / length, width * dx / length
        self.path([(x,y),(x+dx*.36+px,y+dy*.36+py),end,(x+dx*.66-px,y+dy*.66-py)], shade)
        self.path([(x,y),(x+dx*.36+px,y+dy*.36+py),end,(x+dx*.47,y+dy*.47)], side, None)
        self.stroke([(x,y),(x+dx*.46,y+dy*.46),end], vein, 1.4)

    def finish(self):
        return self.image.resize((CELL, CELL), Image.Resampling.LANCZOS)


def botanical(draw, seed, shape, hue, role):
    stem = color(hue + .20, .38, .30)
    jade = color(hue + .21, .38, .50)
    root = color(hue + .13, .34, .21)
    base = color(hue, .51, .46)
    shade = color(hue - .025, .46, .32)
    light = color(hue + .032, .58, .66)
    pale = color(hue + .059, .65, .82)
    draw.pivot = 97
    x, y = seed.randint(81,107), seed.randint(61,89)
    w, h = seed.randint(30,46), seed.randint(25,42)
    draw.stroke([(93,168),(105,143),(85,115),(x,y)], INK, 13)
    draw.stroke([(95,165),(105,143),(87,116),(x,y)], stem, 8)
    for side in (-1, 1):
        draw.leaf(97,163,side*seed.randint(33,61),seed.randint(-29,-8),seed.randint(9,15),root,jade,stem)
        draw.leaf(91,137,side*seed.randint(27,49),seed.randint(-42,-16),seed.randint(8,14),stem,jade,root)
    if shape == "fern":
        for i in range(seed.randint(6,9)):
            yy = 140 - i*12
            reach = seed.randint(30,54) - i*2
            for side in (-1,1):
                draw.leaf(98-i, yy, side*reach, -15-seed.randint(0,19), 8, stem, light, jade)
        draw.leaf(92, 78, seed.randint(-25,28), -60, 13, base, pale, stem)
    elif shape == "cap":
        draw.box(x-18,y+3,35,60,pale,13)
        draw.oval(x,y,w+7,h*.73,base)
        draw.oval(x,y+h*.26,w*.95,h*.35,shade)
        draw.stroke([(x-w*.8,y+h*.31),(x-3,y+h*.58),(x+w*.75,y+h*.31)],light,3)
        for i in range(seed.randint(5,11)):
            draw.oval(x+seed.randint(-w+8,w-8),y-seed.randint(3, max(4,int(h*.55))),3+i%4,3+i%3,light,None)
    elif shape in ("petals", "spikes"):
        count = seed.randint(6,11)
        for i in range(count):
            angle = math.tau*i/count + seed.uniform(-.15,.15)
            if shape == "petals":
                r = min(36, w)
                draw.oval(x+r*math.cos(angle),y+r*math.sin(angle),seed.randint(10,17),seed.randint(9,19),
                          (base,light,shade)[i%3])
            else:
                draw.leaf(x,y,54*math.cos(angle),48*math.sin(angle),10,shade,light,base)
        draw.oval(x,y,w*.61,h*.66,base)
        draw.oval(x-5,y-7,w*.39,h*.34,light,None)
        draw.radial(x+5,y,[8,4]*5,seed.random(),pale)
    elif shape == "shell":
        draw.radial(x,y,[w+7,w+3,w+9,h+16,w+2,w+6,h+3,w+5],.21,shade)
        draw.radial(x-2,y-1,[w*.78,h*.79,w*.85,h*.90,w*.78,h*.85],.2,base)
        draw.stroke([(x-w*.69,y),(x,y-h*.69),(x+w*.64,y-h*.30)], light,4)
        draw.box(x-10,y-7,22,25,stem,4)
        draw.radial(x+1,y+4,[7,3]*4,.1,pale,None)
    elif shape == "fruit":
        for i in range(seed.randint(3,5)):
            angle = i*2.4
            xx, yy = x+math.cos(angle)*seed.randint(10,27),y+math.sin(angle)*seed.randint(12,29)
            radius = seed.randint(15,24)
            draw.oval(xx,yy,radius,radius*seed.uniform(.8,1.24),shade if i==0 else base)
            draw.oval(xx-5,yy-6,radius*.48,radius*.38,light,None)
            draw.oval(xx-8,yy-8,3,2,pale,None)
        draw.leaf(x,y-24,seed.randint(18,42),-seed.randint(10,26),8,stem,jade,root)
    elif shape == "lantern":
        draw.radial(x,y,[w*.9,h,w*.85,h,w*.88,h],.3,shade)
        draw.radial(x,y,[w*.61,h*.66,w*.63,h*.75,w*.58,h*.79],.3,light)
        draw.radial(x+2,y-2,[h*.6,8]*4,seed.uniform(-.6,.6),pale,None)
        draw.box(x-17,y+h*.60,35,12,BRASS,4)
        for i in range(seed.randint(2,4)):
            draw.leaf(x,y-20,(-1)**i * seed.randint(12,34),-seed.randint(20,48),6,base,light,shade)
    else:
        count = 3 + (role == "shoot") + seed.randrange(2)
        for i in range(count):
            yy = y+8+i*8
            xx = x + seed.randint(-22,22)
            rx = seed.randint(17,31)
            ry = seed.randint(12,19)
            draw.stroke([(91,132),(xx-8,yy+9)], stem, 6)
            draw.oval(xx,yy,rx,ry,base)
            draw.stroke([(xx-rx*.5,yy+6),(xx,yy+ry*.66),(xx+rx*.72,yy+1)],shade,3)
            draw.oval(xx-5,yy-5,rx*.44,5,light,None)
            for j in range(2):
                draw.oval(xx+rx*.55-8*j, yy-2-j*2, 2.5, 2.5,pale,None)
    # Seed head markings are part of the drawing and remain visible at fighting scale.
    if shape in ("shell", "cap", "fruit") and seed.randrange(3):
        draw.oval(x+5,y+11,5,4,shade)
        draw.oval(x+6,y+10,2,2,pale,None)


GEAR = (
    ("beacon", ("flag", "leader", "torch", "fire", "light", "king", "tomb")),
    ("horn", ("music", "rock", "punk", "disco", "punk", "speaker", "pop")),
    ("shield", ("armor", "bucket", "shield", "knight", "hard", "brute", "guard")),
    ("drill", ("dig", "mine", "drill", "miner", "painter", "sword", "fighter")),
    ("fins", ("shark", "dolphin", "fish", "diver", "balloon", "beach")),
    ("engine", ("mech", "tank", "machine", "missile", "cannon", "space")),
    ("satchel", ("cargo", "carrier", "bag", "kid", "parcel", "basket", "gift")),
)


def bot_gear(draw, item, x, y, seed, base, enamel, iron, lamp):
    r = seed.randint(13, 20)
    if item == "beacon":
        draw.stroke([(x+5,y+19),(x+1,y-32)], iron, 6)
        draw.path([(x-5,y-28),(x+1,y-39),(x+10,y-33),(x+13,y-22),(x+3,y-17)], BRASS)
        draw.oval(x+4,y-29,4,6,lamp,None)
    elif item == "horn":
        draw.path([(x+r,y-8),(x-r,y-r),(x-r-3,y+r),(x+r,y+7)], base)
        draw.oval(x-r,y,7,r,enamel)
        draw.oval(x-r-1,y,4,r*.66,iron)
    elif item == "shield":
        draw.radial(x,y,[r,r+6,r+2,r+8,r,r+5],.4,iron)
        draw.radial(x-2,y-3,[r*.65,r*.77,r*.67,r*.7,r*.66,r*.75],.4,enamel)
        draw.box(x-6,y-6,11,15,BRASS,2)
    elif item == "drill":
        draw.path([(x+r,y-r*.6),(x-3,y-r*.56),(x-r-13,y+7),(x+2,y+r*.69),(x+r,y+r*.58)],enamel)
        draw.stroke([(x-r-2,y+1),(x-r*.25,y+10),(x+r*.43,y-7)],iron,3)
    elif item == "fins":
        draw.path([(x+r,y-6),(x-r,y-r),(x-r+6,y+1),(x-r,y+r),(x+r,y+8)],base)
        draw.stroke([(x-r+8,y+10),(x-6,y+2),(x-r+6,y-9)],enamel,3)
    elif item == "engine":
        draw.box(x-r,y-r*.54,r*2,r*1.08,iron,4)
        draw.box(x-r-4,y-r*.66,9,r*1.3,BRASS,3)
        draw.oval(x-r-2,y,4,r*.4,lamp)
    else:
        draw.box(x-r*.74,y-r*.5,r*1.52,r*1.4,BRASS,6)
        draw.path([(x-r*.76,y-r*.35),(x+r*.77,y-r*.37),(x+r*.5,y+5),(x-7,y+5)],base)
        draw.oval(x-2,y+6,3,4,lamp)


def automaton(draw, seed, shape, hue, equipment):
    iron = color(hue, .21, .21)
    base = color(hue, .36, .43)
    enamel = color(hue+.04, .47, .62)
    shade = color(hue-.03, .27, .31)
    lamp = color(hue+.38, .62, .81)
    x = seed.randint(90,110)
    draw.pivot = x
    head = seed.randint(48,73)
    y = seed.randint(93,112)
    w, h = seed.randint(22,37), seed.randint(22,32)
    if shape == "crawler":
        w += 13
        h -= 6
        head += 13
        for side in (-1,1):
            xx = x+side*seed.randint(26,40)
            draw.box(xx-19,y+11,39,58,iron,seed.randint(5,12))
            for tooth in range(4):
                draw.box(xx-14,y+17+tooth*11,29,6,shade,3)
            draw.oval(xx,y+53,11,11,base)
    elif shape == "roller":
        y += 4
        xx = x + seed.randint(-9,10)
        rr = seed.randint(24,32)
        draw.oval(xx,174-rr,rr,rr,iron)
        draw.oval(xx,174-rr,rr*.69,rr*.69,enamel)
        draw.radial(xx,174-rr,[rr*.54,rr*.25]*seed.randint(4,7),seed.random(),shade)
        draw.oval(xx,174-rr,rr*.21,rr*.21,BRASS)
        draw.path([(x-12,y+8),(x+w,y+5),(x+w+12,y+13),(x+w-6,y+23),(x-11,y+26)],base)
    elif shape == "wing":
        w -= 4
        for side in (-1,1):
            span = min(77, x-13, CELL-x-13)
            tip = x+side*seed.randint(49,span)
            yy = y-seed.randint(44,69)
            if seed.randrange(2):
                draw.path([(x,y-10),(tip,yy),(tip-side*12,yy+32),(tip-side*24,y+16),(x,y+15)],enamel)
                draw.stroke([(tip,yy),(x+side*22,y+9),(tip-side*24,y+16)],shade,3)
            else:
                anchor = x+side*30
                draw.stroke([(x,y-10),(anchor,yy+18),(tip,yy+12)],iron,7)
                draw.oval(tip-side*7,yy+13,14,8,BRASS)
                draw.oval(tip-side*7,yy+13,9,4,shade)
            draw.box(x+side*29-6,y+7,12,27,iron)
            draw.path([(x+side*29-4,y+33),(x+side*29+4,y+33),(x+side*29,y+seed.randint(44,58))],lamp)
    elif shape == "hopper":
        y -= 5
        head -= 11
        w -= 6
        for side in (-1, 1):
            xx = x+side*seed.randint(10,23)
            spring = [(xx+(-1)**i * (9-i//2), y+25+i*6) for i in range(8)]
            draw.stroke(spring,iron,9)
            draw.stroke(spring,BRASS,4)
            draw.box(xx-13,y+69,27,8,shade,2)
    else:
        if shape == "tower":
            head -= 9
            y += 5
            w -= 8
            h += 11
        if shape == "diver":
            head += 5
            w += 6
        for side in (-1,1):
            xx = x+side*seed.randint(14,27)
            foot = xx + side*seed.randint(1,16)
            knee = (xx+side*seed.randint(0,12),seed.randint(139,151))
            draw.stroke([(x+side*13,y+12),knee,(foot,165)],INK,12)
            draw.stroke([(x+side*13,y+12),knee,(foot,165)],base,7)
            draw.oval(*knee,6,6,BRASS)
            draw.box(foot-12,161,seed.randint(21,28),seed.randint(10,14),iron,5)

    for side in (-1,1):
        shoulder = (x+side*w*.8,y-5)
        length = seed.randint(7,21)
        hand = (max(32,min(160,x+side*(w+length))), y+seed.randint(4,33))
        draw.stroke([shoulder, (hand[0]+side*5, y-3),hand],INK,12)
        draw.stroke([shoulder, (hand[0]+side*5, y-3),hand],base,7)
        draw.oval(*shoulder,7,7,BRASS)
        if side == -1:
            bot_gear(draw, equipment, hand[0], hand[1]-seed.randint(7,22), seed, base, enamel, iron, lamp)
        else:
            draw.path([(hand[0]-6,hand[1]-4),(hand[0]+7,hand[1]-1),
                       (hand[0]+7,hand[1]+9),(hand[0]-1,hand[1]+5),(hand[0]-7,hand[1]+9)],iron)

    if shape in ("diver", "hopper") or seed.randrange(4) == 0:
        draw.oval(x,y,w,h,base)
        draw.oval(x-4,y-5,w*.8,h*.69,enamel)
        draw.oval(x-8,y-9,w*.62,h*.43,base,None)
    elif shape in ("crawler", "tower", "roller"):
        upper = w if shape == "crawler" else w*.58
        draw.path([(x-upper,y-h*.84),(x+upper,y-h),(x+w,y+h*.63),
                   (x+w*.63,y+h),(x-w*.86,y+h),(x-w,y+h*.54)],base)
        draw.stroke([(x-w*.71,y+h*.38),(x-upper*.74,y-h*.55),(x+upper*.61,y-h*.69)],enamel,4)
    else:
        draw.path([(x-w,y-h*.55),(x+w*.55,y-h),(x+w,y-h*.42),(x+w*.57,y+h*.53),
                   (x-6,y+h),(x-w*.79,y+h*.57)],base)
        draw.path([(x-w*.85,y-h*.40),(x+w*.48,y-h*.87),(x+w*.8,y-h*.49),(x-3,y-h*.05)],enamel,None)

    if seed.randrange(2):
        draw.oval(x-5,y-1,10,9,iron)
        draw.oval(x-5,y-1,6,5,lamp,None)
        draw.stroke([(x-6,y+3),(x-2,y-4)],BRASS,2)
    else:
        for i in range(seed.randint(2,5)):
            draw.box(x-14+i*6,y-4-i*.64,3,10,shade,2,None)
    draw.oval(x-w*.58,y+h*.46,2.4,2.4,BRASS,None)
    draw.oval(x+w*.56,y+h*.43,2.4,2.4,BRASS,None)

    draw.box(x-10,head+8,19,max(10,y-head-13),iron,4)
    hw, hh = seed.randint(19,30), seed.randint(11,19)
    if shape == "diver" or seed.randrange(4) == 0:
        draw.oval(x,head,hw+4,hh+5,BRASS)
        draw.oval(x-2,head,hw,hh,shade)
        draw.oval(x-7,head-3,hw*.69,hh*.69,enamel)
    elif shape == "tower" or seed.randrange(3) == 0:
        draw.path([(x-hw,head-3),(x-hw*.44,head-hh),(x+hw*.39,head-hh*.89),
                   (x+hw*.82,head+hh*.77),(x-hw*.68,head+hh)],base)
        draw.stroke([(x-hw*.75,head-3),(x-hw*.34,head-hh*.58),(x+hw*.25,head-hh*.52)],enamel,3)
    else:
        draw.path([(x-hw,head+1),(x-hw*.74,head-hh),(x+hw*.44,head-hh*1.08),
                   (x+hw,head-hh*.13),(x+hw*.65,head+hh),(x-hw*.57,head+hh*.81)],base)
        draw.stroke([(x-hw*.62,head-5),(x-hw*.41,head-hh*.66),(x+hw*.43,head-hh*.70)],enamel,3)
    if shape in ("tower", "wing", "hopper") or seed.randrange(2):
        dx = seed.choice((-1,1))*seed.randint(7,18)
        top = max(10,head-hh-seed.randint(9,21))
        draw.stroke([(x,head-hh+5),(x+dx,top)],iron,4)
        draw.oval(x+dx,top,4.1,4.1,BRASS)
    draw.box(x-hw*.77,head-6,hw*1.21,13,iron,5)
    for i in range(seed.choice((1,2,2,3))):
        draw.oval(x-hw*.53+i*7,head,3.4,3.5,lamp,None)


def garden_contraption(draw, motif, hue, count, lean):
    dark = color(hue, .38, .26)
    glaze = color(hue, .60, .53)
    glass = color(hue+.055, .57, .76)
    jade = color(hue+.16, .38, .42)
    pale = color(hue+.06, .66, .87)
    x = 92+lean
    draw.pivot = 96
    draw.oval(96, 166, 42 if motif == "float" else 29, 12, dark)
    draw.box(73, 152, 45, 17, glaze, 6)
    draw.stroke([(97,156),(83,141),(x,115),(x,83)],INK,15)
    draw.stroke([(97,155),(84,141),(x+1,114),(x,83)],BRASS,8)
    for side in (-1, 1):
        draw.leaf(96,157,side*(42+count%5),-18,11,dark,jade,glass)

    if motif == "nozzle":
        for i in range(count):
            y = 54+i*26
            draw.box(x-20-i*4,y-11,42+i*3,23,dark,9)
            draw.path([(x+8,y-9),(x+43+i*2,y-12),(x+57+i*2,y-19),
                       (x+56+i*2,y+17),(x+41+i*2,y+11),(x+8,y+8)],glaze)
            draw.oval(x+56+i*2,y-1,8,16,BRASS)
            draw.oval(x+58+i*2,y-1,4.5,11.5,dark)
            draw.stroke([(x-12-i*4,y-4),(x+39,y-7)],glass,3)
        draw.leaf(x-14,104,-37,-30,13,jade,glass,dark)
    elif motif == "collector":
        for i in range(count):
            theta = math.tau*i/count
            draw.leaf(x,72,53*math.cos(theta),47*math.sin(theta),12,glaze,glass,dark)
        draw.oval(x,72,33,30,dark)
        draw.oval(x,71,25,22,BRASS)
        draw.oval(x-2,70,19,18,glaze)
        draw.stroke([(x-14,76),(x-5,59),(x+7,64),(x+14,56)],pale,3.5)
    elif motif == "cloche":
        draw.oval(x,83,49,47,glaze)
        draw.oval(x-7,73,34,29,glass)
        draw.box(x-47,93,94,16,dark,6)
        for i in range(count):
            draw.box(x-19+i*18,66+i*5,10,24,pale,4)
        draw.radial(x+20,45,[17,11]*4,.2,BRASS)
    elif motif == "bulkhead":
        height = 64+count*12
        y = 139-height
        draw.path([(x-38,136),(x-40,y+15),(x-23,y),(x+25,y+4),
                   (x+42,y+21),(x+38,133),(x+4,149)],dark)
        draw.path([(x-26,130),(x-28,y+23),(x-17,y+13),(x+20,y+15),
                   (x+31,y+26),(x+28,128),(x+3,139)],glaze)
        for step in range(count+1):
            yy = y+27+step*height/(count+3)
            draw.box(x-22,yy,46,8,BRASS,3)
            draw.oval(x-16,yy+4,3,3,dark,None)
            draw.oval(x+17,yy+4,3,3,dark,None)
    elif motif == "pressure":
        for i in range(count):
            xx = x+(i-(count-1)/2)*27
            yy = 105+(i%2)*15
            draw.oval(xx,yy,22+i%2*4,31-i*2,dark)
            draw.oval(xx-3,yy-3,15,23-i*2,glaze)
            draw.box(xx-6,yy-36,18,15,BRASS,4)
            draw.stroke([(xx-11,yy+8),(xx-11,yy-9),(xx+1,yy-16)],glass,3)
        draw.leaf(x,119,31,-55,7,jade,glass,dark)
    elif motif == "gantry":
        draw.stroke([(x-29,139),(x-19,55),(x+19,37),(x+36,142)],dark,15)
        draw.stroke([(x-28,137),(x-18,55),(x+19,38),(x+36,141)],glaze,8)
        for i in range(count):
            yy = 75+i*16
            draw.leaf(x-19,yy,-19-i*3,-19,8,jade,glass,dark)
            draw.box(x-16,yy-4,41,12,BRASS,4)
        draw.radial(x+17,41,[21,13]*4,.25,glass)
    elif motif == "counterweight":
        draw.stroke([(x-31,148),(x-10,104),(x+39,48)],INK,13)
        draw.stroke([(x-31,146),(x-10,103),(x+37,50)],BRASS,7)
        draw.oval(x-12,106,21,22,dark)
        draw.oval(x-12,105,12,13,glaze)
        draw.path([(x+10,49),(x+52,37),(x+65,53),(x+45,75),(x+23,76)],dark)
        for i in range(count):
            draw.oval(x+28+i*10,51-i%2*11,12,15,glaze)
            draw.oval(x+25+i*10,48-i%2*11,5,6,glass,None)
    elif motif == "suspension":
        for side in (-1, 1):
            draw.stroke([(x,140),(x+side*29,107),(x+side*38,68),(x+side*20,44)],dark,13)
            draw.stroke([(x,140),(x+side*29,107),(x+side*38,68),(x+side*20,44)],glaze,7)
            draw.oval(x+side*21,45,7,13,BRASS)
        for i in range(count):
            draw.radial(x-8+i*6,76+i*11,[13,7]*4,.18*i,glass,dark)
    elif motif == "float":
        draw.path([(x-63,125),(x-35,105),(x+32,104),(x+66,119),
                   (x+43,144),(x-37,146)],dark)
        draw.oval(x,118,55,15,glaze)
        for i in range(count):
            draw.leaf(x-26+i*18,126,-12+i*6,-51+i%2*10,11,jade,glass,dark)
    else:
        for i in range(count):
            yy = 60+i*19
            draw.radial(x+i*3,yy,[34,28,34,26,30,29],.22,glaze)
            draw.radial(x+i*3,yy,[21,17,21,14,19,14],.22,glass)
            draw.oval(x+i*3,yy,7,7,pale)
        if motif == "lantern":
            draw.leaf(x,61,-19,-32,10,dark,glass,BRASS)


def machine_signature(draw, motif, hue, count, lean, antenna=None):
    iron = color(hue, .26, .24)
    base = color(hue, .49, .49)
    enamel = color(hue+.05, .52, .68)
    light = color(hue+.39, .64, .83)
    x = 94+lean
    draw.pivot = 94
    if motif in ("roller", "sloop", "bulkhead"):
        for offset in (-37, 0, 38):
            draw.oval(x+offset,154,18,18,iron)
            draw.oval(x+offset,154,11,11,BRASS)
            draw.oval(x+offset,154,5,5,iron)
        draw.path([(x-63,117),(x+57,118),(x+53,147),(x-37,148)],base)
    elif motif == "wing":
        for side in (-1, 1):
            draw.path([(x,103),(x+side*65,45),(x+side*56,109),
                       (x+side*47,137),(x,124)],enamel)
            draw.stroke([(x+side*56,112),(x+side*25,116),(x+side*61,56)],iron,6)
            draw.leaf(x+side*23,127,side*12,33,8,iron,light,BRASS)
    elif motif == "spring":
        for side in (-1, 1):
            draw.stroke([(x+side*25+i%2*8,112+i*9) for i in range(6)],BRASS,9)
            draw.box(x+side*25-11,160,31,11,iron,3)
    else:
        for side in (-1, 1):
            draw.stroke([(x+side*19,116),(x+side*34,136),(x+side*41,166)],iron,13)
            draw.stroke([(x+side*19,116),(x+side*34,136),(x+side*41,166)],enamel,6)
            draw.oval(x+side*33,136,7,7,BRASS)
            draw.box(x+side*40-12,160,26,12,iron,4)
    draw.path([(x-46,114),(x-26,65),(x+26,71),(x+44,114),
               (x+23,138),(x-32,137)],iron)
    draw.path([(x-31,113),(x-17,75),(x+17,80),(x+31,112),
               (x+19,126),(x-19,122)],base)
    if motif == "bulkhead":
        for i in range(count):
            draw.path([(x-40+i*4,76+i*13),(x+41-i*3,79+i*13),
                       (x+35-i*3,92+i*13),(x-45+i*4,89+i*13)],enamel)
    elif motif in ("gantry", "suspension"):
        for side in (-1, 1):
            draw.stroke([(x+side*20,107),(x+side*56,81),(x+side*53,47)],BRASS,8)
            draw.radial(x+side*54,47,[21,12]*4,.15,enamel)
    elif motif in ("roller", "sloop"):
        draw.path([(x+16,91),(x-19,76),(x-52,66),(x-58,85),(x-19,104)],enamel)
        draw.oval(x-53,74,8,15,iron)
    for i in range(count):
        draw.oval(x-14+i*8,103+i%2*3,3.6,5,light)
    crown = 26+count*4
    if motif in ("courier", "gantry"):
        draw.path([(x-crown/2,62),(x-17,58-count*5),(x+14,33+count*2),
                   (x+crown/2,60),(x+14,82),(x-11,82)],base)
    else:
        draw.oval(x,61,crown/2,19,BRASS)
        draw.oval(x-2,60,crown/2-5,13,base)
    draw.box(x-crown/2+4,58,crown-7,12,iron,5)
    draw.stroke([(x-11,64),(x+8,62)],light,3)
    if antenna is not None:
        offset, height, radius = antenna
        draw.stroke([(x,55),(x+offset/2,43),(x+offset,height)],iron,6)
        draw.radial(x+offset,height,[radius,radius*.62]*4,.18,BRASS)
        draw.oval(x+offset,height,3.2,3.2,light,None)


def portrait(kind, identifier, entry):
    digest = hashlib.sha256(f"{kind}:{identifier}".encode()).digest()
    seed = random.Random(int.from_bytes(digest[:12], "big"))
    description = " ".join(str(entry.get(name, "")) for name in
                           ("behavior", "name_en", "zombieClass", "tags", "family", "stats")).lower()
    world = str(entry.get("world", "")).lower()
    hue = WORLDS.get(world, seed.random()) + seed.uniform(-.12,.12)
    draw = Drawing()
    profile = (PLANT_SIGNATURES if kind == "plant" else ZOMBIE_SIGNATURES).get(identifier)
    artwork = "dedicated" if profile else "variant"
    if profile:
        shape, tint, count, lean = profile
        painter = garden_contraption if kind == "plant" else machine_signature
        painter(draw, shape, tint, count, lean)
    elif entry.get("artRole") == "boss":
        description = f"{identifier} {entry.get('className','')}".lower()
        shape = find_shape(description, (
            ("wing", ("sky", "vulture", "fly", "dragon")),
            ("sloop", ("beach", "pirate", "fish", "sea", "atlantis")),
            ("roller", ("cannon", "train", "catapult", "steam", "vehicle")),
            ("suspension", ("magic", "wind", "zodia", "renai", "mus")),
        ), seed.choice(("bulkhead", "gantry", "spring", "roller")))
        machine_signature(draw, shape, hue, seed.randint(2, 5), seed.randint(-12, 12),
                          (seed.randint(-24, 24), seed.randint(15, 37), seed.randint(7, 11)))
    elif kind == "plant":
        shape = find_shape(identifier.lower(), PLANT_SHAPES, "")
        if not shape:
            shape = find_shape(description, PLANT_SHAPES, seed.choice(PLANT_SHAPES)[0])
        botanical(draw, seed, shape, hue, entry.get("behavior"))
    else:
        shape = find_shape(identifier.lower(), BOT_SHAPES, "")
        if not shape:
            shape = find_shape(description, BOT_SHAPES, seed.choice(BOT_SHAPES)[0])
        item = find_shape(identifier.lower(), GEAR, "")
        if not item:
            item = find_shape(description, GEAR, seed.choice(GEAR)[0])
        # Roster armor tiers are visually legible across adjacent family members.
        armor = re.search(r"(?:_|^)armor([1-4])(?:_|$)", identifier)
        if armor:
            item = "shield"
            hue += .055 * int(armor[1])
        automaton(draw, seed, shape, hue, item)
    foot = (draw.pivot + GUTTER) * CELL / (CELL + 2*GUTTER)
    return draw.finish(), shape, foot, artwork


def atlas(entries):
    sheets, manifest, silhouettes, drawings = [], {}, set(), set()
    for i, ((kind, identifier), entry) in enumerate(sorted(entries.items())):
        index, slot = divmod(i, GRID*GRID)
        if not slot:
            sheets.append(Image.new("RGBA", (CELL*GRID, CELL*GRID)))
        ox, oy = (slot%GRID)*CELL, (slot//GRID)*CELL
        art, shape, foot, artwork = portrait(kind, identifier, entry)
        alpha = art.getchannel("A")
        left, top, right, bottom = alpha.getbbox()
        if min(left, top, CELL-right, CELL-bottom) < 2 or not left <= foot <= right:
            raise ValueError(f"{kind}:{identifier} is clipped")
        silhouette = hashlib.sha256(alpha.point(lambda p: 255 if p > 128 else 0).tobytes()).hexdigest()
        drawing = hashlib.sha256(art.tobytes()).hexdigest()
        if silhouette in silhouettes or drawing in drawings:
            raise ValueError(f"Duplicate drawing for {kind}:{identifier}")
        silhouettes.add(silhouette)
        drawings.add(drawing)
        sheets[index].paste(art, (ox,oy))
        manifest[f"{kind}:{identifier}"] = {
            "sheet": index, "rect": [ox+left,oy+top,right-left,bottom-top],
            "foot": round(foot-left, 2), "shape": shape, "artwork": artwork, "sha256": drawing,
        }
    return sheets, {"version": 1, "tileSize": CELL, "sheetSize": CELL*GRID, "portraits": manifest}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Verify manifest and atlas pixels")
    arguments = parser.parse_args()
    sheets, manifest = atlas(roster())
    file = OUTPUT / "portraits.json"
    if arguments.check:
        if json.loads(file.read_text(encoding="utf-8")) != manifest:
            raise ValueError("The portrait manifest is stale")
    else:
        OUTPUT.mkdir(parents=True, exist_ok=True)
        file.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    for i, sheet in enumerate(sheets):
        file = OUTPUT / f"portraits-{i:02}.png"
        if arguments.check:
            with Image.open(file) as existing:
                if existing.mode != "RGBA" or existing.size != sheet.size or existing.tobytes() != sheet.tobytes():
                    raise ValueError(f"Stale or damaged atlas: {file}")
        else:
            sheet.save(file, optimize=True)
    print(f"{len(manifest['portraits'])} distinct drawings and silhouettes across {len(sheets)} sheets")


if __name__ == "__main__":
    main()
