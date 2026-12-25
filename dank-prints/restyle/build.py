#!/usr/bin/env python3
"""Dank Prints static site generator.

Edit copy here, then run:  python3 build.py
Output goes to ./site (HTML pages, sitemap.xml, robots.txt, llms.txt).
CSS/JS/images live in ./site/assets and are edited directly.
"""
import json
import math
from datetime import date
from html import escape
from pathlib import Path

ROOT = Path(__file__).parent / "site"

# ---------------------------------------------------------------------------
# Business facts. PLACEHOLDERS are flagged in AUDIT.md — confirm before launch.
# ---------------------------------------------------------------------------
SITE = "https://dankprints.xyz"
NAME = "Dank Prints"
EMAIL = "hello@dankprints.xyz"
INSTAGRAM = "https://www.instagram.com/dankprints"  # PLACEHOLDER (not in schema until confirmed)
TOWN = "Bournemouth"
AREAS = ["Bournemouth", "Poole", "Christchurch", "Wimborne", "Ferndown", "Sandbanks",
         "Westbourne", "Boscombe", "Southbourne", "Parkstone", "Broadstone", "Dorset"]
TODAY = date.today().isoformat()


def asset_version(rel):
    """Short content hash so browsers pick up CSS/JS changes after each deploy."""
    import hashlib
    return hashlib.md5((ROOT / rel).read_bytes()).hexdigest()[:8]

COLOURS = {"resin": "var(--blue)", "fdm": "var(--green)", "neon": "var(--yellow)",
           "custom": "var(--orange)", "quote": "var(--pink)"}

# ---------------------------------------------------------------------------
# Icons (single stroke family, 48px grid, currentColor)
# ---------------------------------------------------------------------------
def icon(name, label=None):
    paths = {
        "resin": '<path d="M24 5c0 0-12 14-12 23a12 12 0 0 0 24 0C36 19 24 5 24 5z"/><path d="M18 29a6 6 0 0 0 6 6"/><path d="M6 43h36"/>',
        "fdm": '<path d="M14 5h20v10H14z"/><path d="M18 15h12l-4 9h-4z"/><path d="M24 24v3"/><path d="M8 33h32"/><path d="M10 38h28"/><path d="M6 43h36"/>',
        "neon": '<path d="M6 30c3-14 8-14 10 0s7 14 10 0 7-14 10 0 5 10 6 6"/><path d="M10 40v4M24 40v4M38 40v4"/><path d="M4 40h40"/>',
        "custom": '<path d="M24 5l16 9v18l-16 9-16-9V14z"/><path d="M8 14l16 9 16-9"/><path d="M24 23v18"/>',
        "quote": '<path d="M6 9h36v24H22l-10 8v-8H6z"/><path d="M15 18h18M15 24h11"/>',
        "smile": '<circle cx="24" cy="24" r="18"/><path d="M17 20v2M31 20v2"/><path d="M15 28c4 7 14 7 18 0"/>',
        "card": '<rect x="5" y="11" width="38" height="26" rx="4"/><path d="M5 19h38"/><path d="M11 30h10"/>',
        "pin": '<path d="M24 43s-13-12-13-22a13 13 0 0 1 26 0c0 10-13 22-13 22z"/><circle cx="24" cy="21" r="4.5"/>',
    }
    aria = f'role="img" aria-label="{escape(label)}"' if label else 'aria-hidden="true" focusable="false"'
    return (f'<svg viewBox="0 0 48 48" fill="none" stroke="currentColor" stroke-width="3" '
            f'stroke-linecap="round" stroke-linejoin="round" {aria}>{paths[name]}</svg>')


TAG_PATHS = (Path(__file__).parent / "tag_paths.txt").read_text().split("\n")[:3]


def tag_svg(cls="tag", drip=False):
    """Ed's hand-painted "dank" tag. drip=True lets the long drip run out of the bottom."""
    extra = ' style="overflow:visible"' if drip else ""
    paths = "".join(f'<path d="{d}"/>' for d in TAG_PATHS)
    return (f'<svg class="{cls}" viewBox="160 190 1700 720" fill="currentColor" aria-hidden="true" '
            f'focusable="false"{extra}>{paths}</svg>')


def layers(top=-60, r=210, step=15):
    """A circle sliced into print layers. top=-r gives the finished sun."""
    out, i = [], 0
    ys = [y for y in range(-r + 5, r - 4, step) if y >= top]
    for y in reversed(ys):
        hw = math.sqrt(max(r * r - (y + 6) ** 2, 0))
        out.append(f'<rect x="{-hw:.0f}" y="{y}" width="{2 * hw:.0f}" height="11.5" rx="5.7" style="--i:{i}"/>')
        i += 1
    return "".join(out)


GRAD = ('<defs><linearGradient id="{0}" x1="0" y1="-210" x2="0" y2="210" gradientUnits="userSpaceOnUse">'
        '<stop offset="0" stop-color="#FFC94A"/><stop offset="1" stop-color="#EE6A1F"/></linearGradient></defs>')


def printer_svg():
    """Hero picture: a printer part-way through printing the sun."""
    return (f'<svg class="printer" viewBox="-322 -330 644 574" role="img" aria-label="A 3D printer building an orange sun, layer by layer">'
            f'{GRAD.format("g-hero")}<circle r="209" class="ghost"/><g class="layers" fill="url(#g-hero)">{layers(-55)}</g>'
            '<g fill="#F1EADB"><path d="M-300-318h16v548h-16zM284-318h16v548h-16z"/><rect x="-316" y="-318" width="632" height="22" rx="4"/>'
            '<rect x="-316" y="214" width="632" height="26" rx="5"/></g>'
            '<g class="gantry"><rect x="-284" y="-150" width="568" height="14" fill="#F1EADB"/><g class="head">'
            '<rect x="-36" y="-187" width="72" height="88" rx="9" fill="#F1EADB"/><circle cy="-148" r="17" fill="#1B1A18"/>'
            '<circle cy="-148" r="4" fill="#FFC94A"/><path d="M-15-99h30l-10 34h-10z" fill="#1B1A18"/></g></g></svg>')


def sun_svg(cls="sun"):
    return (f'<svg class="{cls}" viewBox="-212 -212 424 424" aria-hidden="true" focusable="false">'
            f'{GRAD.format("g-" + cls)}<g fill="url(#g-{cls})">{layers(-210)}</g></svg>')


ART = {
    # resin: a small rocket, printed nose down off the build plate
    "resin": '<rect x="70" y="24" width="260" height="26" rx="5" fill="#1B1A18"/><path d="M190 0h20v26h-20z" fill="#1B1A18"/>'
             '<path d="M160 50v44M187 50v36M213 50v36M240 50v44" stroke="#1B1A18" stroke-width="4"/>'
             '<path d="M168 88h64v24h-64z" fill="#1B1A18"/><path d="M160 160l-34-20V88l42 26zM240 160l34-20V88l-42 26z" fill="#C42A1A"/>'
             '<path d="M160 106h80c12 60 2 116-40 160-42-44-52-100-40-160z" fill="#F07A22"/><circle cx="200" cy="160" r="19" fill="#F1EADB"/><circle cx="200" cy="160" r="10" fill="#1B1A18"/>'
             '<path d="M60 232h280v40a16 16 0 0 1-16 16H76a16 16 0 0 1-16-16z" fill="#FFC94A" opacity=".85"/>',
    # fdm: a gear in visible layers
    "fdm": '<path d="M40 252h320v18H40z" fill="#1B1A18"/><g fill="#C42A1A">' + "".join(
             f'<rect x="{92 + (0 if (i // 3) % 2 else 20)}" y="{240 - i * 13}" width="{216 - (0 if (i // 3) % 2 else 40)}" height="10" rx="5"/>' for i in range(12)) +
             '</g><circle cx="200" cy="174" r="34" fill="#E1D9C7"/><path d="M186 30h28v32l-9 22h-10l-9-22z" fill="#1B1A18"/><path d="M40 40h320" stroke="#1B1A18" stroke-width="8"/>',
    # neon: one line of light
    "neon": '<rect x="30" y="34" width="340" height="232" rx="16" fill="#1B1A18"/><g fill="none" stroke-linecap="round" stroke-linejoin="round">'
            '<path d="M78 178c22-86 62-86 62-10s46 60 60-10 50-66 58-10 44 50 64-26" stroke="#F07A22" stroke-width="30" opacity=".28"/>'
            '<path d="M78 178c22-86 62-86 62-10s46 60 60-10 50-66 58-10 44 50 64-26" stroke="#FFC94A" stroke-width="11"/></g>'
            '<g fill="#F1EADB"><circle cx="52" cy="56" r="5"/><circle cx="348" cy="56" r="5"/><circle cx="52" cy="244" r="5"/><circle cx="348" cy="244" r="5"/></g>',
    # custom: wireframe becoming solid
    "custom": '<path d="M200 40l110 58v112l-110 58z" fill="#F07A22"/><path d="M200 156l110-58v112l-110 58z" fill="#C42A1A"/>'
              '<g fill="none" stroke="#1B1A18" stroke-width="5" stroke-linejoin="round"><path d="M200 40L90 98v112l110 58M90 98l110 58M200 40v228" /><path d="M145 69l110 58M145 127v112M90 154l110 58" stroke-dasharray="3 9" stroke-linecap="round"/></g>',
}


def work_photos(key):
    """Real photos live in site/assets/img/work, named like resin-1-painted-dragon.jpg.
    The words after the number become the alt text."""
    found = [f for f in sorted((ROOT / "assets/img/work").glob(f"{key}-*")) if f.suffix.lower() in (".jpg", ".jpeg", ".png", ".webp")]
    return [(f"/assets/img/work/{f.name}", " ".join(f.stem.split("-")[2:]) or f"{key} print by Dank Prints") for f in found]


def picture(key, ratio="4 / 3"):
    """First real photo for a service, or its drawing until there is one."""
    shots = work_photos(key)
    if shots:
        return f'<figure class="plate" style="--ratio:{ratio}"><img src="{shots[0][0]}" alt="{escape(shots[0][1])}" loading="lazy"></figure>'
    return (f'<figure class="plate" style="--ratio:{ratio}"><svg viewBox="0 0 400 300" aria-hidden="true" focusable="false">'
            f'{ART[key]}</svg></figure>')


# ---------------------------------------------------------------------------
# Services
# ---------------------------------------------------------------------------
SERVICES = [
    {
        "key": "resin", "slug": "resin-3d-printing", "nav": "Resin",
        "tile": "Resin", "tile_sub": "Minis, figures, fine detail",
        "title": "Resin 3D Printing in Bournemouth | Miniatures & Fine Detail | Dank Prints",
        "desc": "High-detail resin 3D printing in Bournemouth on an Elegoo Saturn 4 Ultra. Tabletop miniatures, figures, busts and small parts with crisp detail. Free quotes, pay securely by Stripe, local collection or UK post.",
        "h1": "Resin 3D printing in Bournemouth",
        "lede": "When the detail is the point. We print on an Elegoo Saturn 4 Ultra, a 12K resin printer that resolves textures, faces and fine edges a filament printer can't touch.",
        "short": "Crisp, high-resolution prints for anything small and detailed: tabletop armies, figures, busts, jewellery masters and display pieces.",
        "chips": ["Elegoo Saturn 4 Ultra", "12K resolution", "Down to 0.025 mm layers", "Supports removed + cured"],
        "service_type": "Resin 3D printing",
        "spec": [("Machine", "Elegoo Saturn 4 Ultra (12K mono LCD)"),
                 ("Max print size", "About 218 × 122 × 220 mm"),
                 ("Layer height", "0.025 to 0.05 mm"),
                 ("Finish", "Washed, cured, supports removed"),
                 ("Typical turnaround", "3 to 7 working days")],
        "goodfor": [("Tabletop miniatures", "D&D parties, Warhammer squads, bases and terrain bits."),
                    ("Figures and busts", "Display pieces, collectibles and your own sculpts."),
                    ("Jewellery masters", "Rings and pendants for casting or try-ons."),
                    ("Product samples", "Small mock-ups that need to look finished in photos."),
                    ("Cosplay details", "Badges, emblems, buckles and small props."),
                    ("Scale models", "Railway details, figures and model kit parts.")],
        "materials": [("Standard resin", "Display models, minis", "Sharpest detail, smooth finish. A bit brittle if dropped."),
                      ("ABS-like (tough) resin", "Minis that get handled, snap-fit bits", "Flexes before it breaks. Our default for gaming minis."),
                      ("Water-washable resin", "General models", "Same detail, easier clean-up, slightly softer."),
                      ("Clear resin", "Display pieces, lenses, gems", "Can be polished or clear-coated for a glassier look.")],
        "body": """
<h2 class="h2 condensed">Why resin?</h2>
<p>Resin printers cure liquid resin with light, one ultra-thin layer at a time. The result is a print with almost no visible layer lines and detail small enough to show eyelids on a 32 mm mini. If your model is under about 20 cm and fine detail matters, resin is usually the right call.</p>
<p>The trade-off: resin parts aren't as tough as plastic filament, and big solid parts get expensive. For larger, functional or chunky prints, <a class="text-link" href="/fdm-3d-printing/">FDM printing</a> is often the better fit. Not sure? Send us the file and we'll tell you which suits the job.</p>
<h3>What you get back</h3>
<ul>
<li>Washed and fully UV-cured prints, safe to handle</li>
<li>Supports removed and contact points cleaned up</li>
<li>Unpainted grey, white or clear as standard, ready for primer</li>
<li>Packed properly so nothing snaps in the post</li>
</ul>
<h3>Bring your own files, or don't</h3>
<p>Send us STL, OBJ or 3MF files you've bought or made, or a pre-supported Lychee/Chitubox file. Got a link from MyMiniFactory, Patreon or Cults3D? Share it. Only have an idea? Our <a class="text-link" href="/3d-design-modelling/">3D design service</a> can model it first.</p>
""",
        "gallery": ["Painted resin miniature on a hex base, close up", "Saturn 4 Ultra mid-print, build plate rising out of the vat", "Batch of unpainted grey minis lined up on a cutting mat"],
        "faqs": [
            ("How much does resin 3D printing cost?", "Every job gets a fixed quote before anything prints. Price depends on how much resin the model uses, how many you need and how long it takes on the printer. A batch of minis is often cheaper per piece than a single one, because they share print time."),
            ("Can you print pre-supported files?", "Yes. If your files come pre-supported we'll use those supports. If not, we'll support them ourselves and check for anything likely to fail before printing."),
            ("Do you paint the prints?", "Prints come unpainted as standard. If you'd like priming or painting, say so in your quote request and we'll tell you what's possible."),
            ("How big can a resin print be?", "On the Saturn 4 Ultra, up to about 218 × 122 × 220 mm in one piece. Bigger models can be split into parts and glued, or printed in FDM instead."),
        ],
    },
    {
        "key": "fdm", "slug": "fdm-3d-printing", "nav": "FDM",
        "tile": "FDM", "tile_sub": "Strong parts, bigger prints",
        "title": "FDM 3D Printing in Bournemouth | Bambu Lab Prints & Prototypes | Dank Prints",
        "desc": "Fast, strong FDM 3D printing in Bournemouth on Bambu Lab printers. Prototypes, replacement parts, cosplay, organisers and multi-colour prints in PLA, PETG and TPU. Free quotes, Stripe payment, local collection or UK post.",
        "h1": "FDM 3D printing in Bournemouth",
        "lede": "Strong, quick and cost-effective. We print in plastic filament on Bambu Lab machines, so you get accurate parts, clean surfaces and multi-colour prints without the wait.",
        "short": "Tough plastic prints for things that get used: prototypes, replacement parts, brackets, enclosures, organisers and multi-colour pieces.",
        "chips": ["Bambu Lab", "Multi-colour (AMS)", "PLA, PETG, TPU", "Functional parts"],
        "service_type": "FDM 3D printing",
        "spec": [("Machine", "Bambu Lab, with AMS multi-colour"),
                 ("Max print size", "Up to 256 × 256 × 256 mm"),
                 ("Layer height", "0.08 to 0.28 mm"),
                 ("Materials", "PLA, PETG, TPU and more"),
                 ("Typical turnaround", "2 to 5 working days")],
        "goodfor": [("Prototypes", "Test the fit and feel of a product before you pay for tooling."),
                    ("Replacement parts", "Broken clips, knobs, brackets and covers that nobody sells any more."),
                    ("Cosplay and props", "Helmets, armour pieces and big props, printed in sections."),
                    ("Organisers and mounts", "Desk tidies, wall mounts, cable management, Gridfinity."),
                    ("Signs and logos", "Multi-colour lettering and 3D logos for shops and events."),
                    ("Short production runs", "Tens or hundreds of the same part for a small business.")],
        "materials": [("PLA", "Models, prototypes, decor", "Easy, accurate, loads of colours. Softens in a hot car."),
                      ("PETG", "Functional and outdoor-ish parts", "Tougher and more heat-resistant than PLA, slightly glossy."),
                      ("TPU", "Bumpers, grips, seals, phone cases", "Rubbery and flexible. Prints slower."),
                      ("Silk and matte PLA", "Gifts, display pieces, signs", "Shiny metallic or flat chalky finishes.")],
        "body": """
<h2 class="h2 condensed">Why FDM?</h2>
<p>FDM (fused deposition modelling) printers melt plastic filament and lay it down line by line. It's the workhorse of 3D printing: strong, quick, and cheap enough per gram that bigger parts and batches stay affordable.</p>
<p>Bambu Lab printers are some of the fastest and most reliable around, and with the AMS system we can print in up to four colours in one go. That means multi-colour logos, labelled parts and two-tone designs without painting.</p>
<h3>Accurate parts that fit</h3>
<p>For functional parts we'll pick the material, wall thickness and print orientation for strength, not just looks. Send measurements or the broken original and we'll make sure the new one fits. Layer lines are visible up close on FDM prints; if you need a glassy-smooth surface, ask about <a class="text-link" href="/resin-3d-printing/">resin printing</a> instead.</p>
<h3>What to send</h3>
<p>STL, 3MF, OBJ or STEP files are perfect. Found something on Printables, Thingiverse or MakerWorld? Just send the link. No file at all? Our <a class="text-link" href="/3d-design-modelling/">3D design service</a> can measure and model the part for you.</p>
""",
        "gallery": ["Multi-colour PLA logo sign fresh off the build plate", "Bambu Lab printer with AMS spools loaded in four colours", "Replacement plastic clip next to the broken original"],
        "faqs": [
            ("How much does FDM 3D printing cost?", "You'll get a fixed price before we print. It's based on the material used, print time and any multi-colour or finishing work. Batches of the same part cost less per piece."),
            ("Can you print in more than one colour?", "Yes. Our Bambu Lab setup prints up to four colours in one print using the AMS. Multi-colour prints take longer and use more filament, so they cost a bit more."),
            ("Are FDM prints strong enough for real use?", "For most household, hobby and prototype parts, yes. We'll choose PETG or a stronger material and the right settings when strength matters. We don't make safety-critical parts such as anything load-bearing for people."),
            ("What's the biggest thing you can print?", "Up to 256 mm in each direction in one piece. Larger items like helmets and props are printed in sections that fit together."),
        ],
    },
    {
        "key": "neon", "slug": "neon-signs", "nav": "Neon",
        "tile": "Neon", "tile_sub": "Custom LED neon signs",
        "title": "Custom LED Neon Signs in Bournemouth | Logos, Names & Quotes | Dank Prints",
        "desc": "Custom LED neon signs made in Bournemouth. Business logos, names, wedding signs and quotes on clear acrylic, any colour. Preview your sign online, get a free quote and pay securely by Stripe. UK delivery.",
        "h1": "Custom LED neon signs in Bournemouth",
        "lede": "Your words, your logo, glowing on the wall. Our signs are made with LED neon flex on clear acrylic, so they look like classic neon but run cool, use little power and plug into the wall.",
        "short": "Custom LED neon for shops, bars, weddings, gaming setups and bedrooms. Any wording, any colour, cut to shape on clear acrylic.",
        "chips": ["LED neon flex", "Clear acrylic backing", "Dimmable", "Plug-in, low voltage"],
        "service_type": "Custom LED neon sign making",
        "spec": [("Light source", "LED neon flex, 12V"),
                 ("Backing", "Clear acrylic, cut to shape or rectangle"),
                 ("Sizes", "From about 40 cm to 120 cm wide"),
                 ("Includes", "Plug adapter, dimmer, wall fixings"),
                 ("Typical turnaround", "2 to 3 weeks")],
        "goodfor": [("Business logos", "Shopfronts, salons, cafés, barbers and reception walls."),
                    ("Weddings and parties", "Names, dates and 'better together' for the backdrop."),
                    ("Bars and restaurants", "Your name, your menu joke, your photo spot."),
                    ("Gaming and streaming setups", "Your tag behind you on camera."),
                    ("Bedrooms and studios", "A quote, a word, a vibe."),
                    ("Events and pop-ups", "Signs that pack down and travel.")],
        "materials": [],
        "body": """
<h2 class="h2 condensed">LED neon, explained</h2>
<p>Traditional neon is hand-bent glass tube filled with gas and run at high voltage. LED neon gives the same soft, continuous glow using flexible silicone tube with LEDs inside. It's lighter, tougher, far cheaper to run, cool to the touch and safe to hang in a kid's room or a busy bar.</p>
<p>Every sign is mounted on clear acrylic, either cut around the shape of the lettering or as a clean rectangle. It plugs into a normal socket through a low-voltage adapter, and a dimmer comes as standard.</p>
<h3>Logos work too</h3>
<p>Send your logo as a vector file (AI, EPS, SVG or PDF) if you have one, or a high-res PNG if you don't. Some detailed logos need simplifying to work in neon line; we'll show you a mock-up before anything is made.</p>
<h3>Indoor as standard</h3>
<p>Our signs are made for indoor use. If you need one for outside or a shop window that gets hot sun, tell us in your quote request.</p>
""",
        "gallery": ["Pink LED neon script sign on a brick wall, lit", "Neon business logo above a café counter", "Close-up of neon flex mounted on clear acrylic"],
        "faqs": [
            ("How much does a custom neon sign cost?", "It depends on size, how many letters or how much line the design needs, and the number of colours. Use the previewer above, then request a quote and you'll get a fixed price with a secure payment link."),
            ("Is it real glass neon?", "No. We use LED neon flex, which looks very similar but is safer, more durable, cooler and much cheaper to run than glass neon."),
            ("Can I see it before it's made?", "Yes. Before we make anything we'll send a mock-up of your sign showing size, colours and lettering for you to approve."),
            ("How is it powered and mounted?", "It plugs into a standard UK socket via a 12V adapter. It comes with a dimmer and wall fixings, and can also hang from chains."),
        ],
    },
    {
        "key": "custom", "slug": "3d-design-modelling", "nav": "Custom",
        "tile": "Custom", "tile_sub": "3D design + one-offs",
        "title": "3D Design & Modelling in Bournemouth | Custom Parts & One-Offs | Dank Prints",
        "desc": "Custom 3D design and modelling in Bournemouth. We turn sketches, photos and broken parts into print-ready 3D files, then print them. Replacement parts, prototypes, gifts and file repair. Free quotes, Stripe payment.",
        "h1": "3D design and modelling in Bournemouth",
        "lede": "No file? No problem. Bring us a sketch, a photo, a measurement or the broken bit, and we'll model it, print it and post it. This is where the weird requests live.",
        "short": "We turn ideas, sketches, photos and broken parts into 3D files, then print them. Also: fixing broken STL files that won't print.",
        "chips": ["Sketch to 3D model", "Replacement parts", "STL repair", "You keep the file"],
        "service_type": "3D design and modelling",
        "spec": [("Starts from", "A sketch, photo, measurements or object"),
                 ("You receive", "The print, plus the 3D file if you want it"),
                 ("File formats", "STL, 3MF, STEP, OBJ"),
                 ("Revisions", "Mock-up renders to approve before printing"),
                 ("Typical turnaround", "1 to 3 weeks, depending on the design")],
        "goodfor": [("Replacement parts", "That one clip for the dishwasher. The knob off the vintage hi-fi."),
                    ("Product prototypes", "Turn a sketch into something you can hold and test."),
                    ("Personalised gifts", "Names, faces, in-jokes and pets, made solid."),
                    ("Cosplay builds", "Props and armour modelled from reference images."),
                    ("File repair", "Broken, non-manifold or too-thin STLs fixed so they print."),
                    ("Business bits", "Branded keyrings, display stands and custom packaging inserts.")],
        "materials": [],
        "body": """
<h2 class="h2 condensed">From idea to object</h2>
<p>Most people who need something 3D printed don't have a 3D file, and that's fine. We'll model it from whatever you've got: a sketch on a napkin, a photo with a ruler next to it, a few measurements, or the original part posted or dropped off in Bournemouth.</p>
<p>Before anything is printed, you'll get a render to check. Once you're happy, we print it in whichever process suits it best, <a class="text-link" href="/resin-3d-printing/">resin</a> for fine detail or <a class="text-link" href="/fdm-3d-printing/">FDM</a> for strength and size.</p>
<h3>Replacement parts</h3>
<p>Manufacturers stop selling spares long before the thing itself wears out. If it's plastic and it's broken, we can usually measure it, model it and print a new one stronger than the original.</p>
<h3>Fixing files that won't print</h3>
<p>Downloaded a model that's full of holes, too thin, or crashes your slicer? We'll repair and prepare it so it prints first time, whether we print it or you do.</p>
<h3>Who owns the design?</h3>
<p>If we design something from scratch for you, it's yours. You can have the files, print more yourself or bring it back for repeats.</p>
""",
        "gallery": ["Hand sketch next to the finished 3D-printed object", "Screen showing a CAD model of a replacement part", "Calipers measuring a broken plastic part"],
        "faqs": [
            ("How much does 3D design cost?", "Design is priced on how long it takes to model. A simple replacement bracket is quick; a detailed character takes longer. Your quote shows design and printing as separate lines, as one fixed price."),
            ("What do you need from me?", "As much as you have: photos from a few angles, measurements, a sketch, reference images or the original part. We'll ask if anything's missing."),
            ("Can you copy an existing product?", "We can make replacement parts for things you own. We won't copy someone else's protected design to sell, or make anything that infringes a trademark or patent."),
            ("Do I get the 3D file?", "Yes, if we design it for you from scratch, you can have the file in STL, 3MF or STEP."),
        ],
    },
]

# SERP-length titles (<=60) and descriptions (<=158), kept separate from body copy.
META = {
    "resin": ("Resin 3D Printing in Bournemouth | Dank Prints",
              "High-detail resin 3D printing in Bournemouth on an Elegoo Saturn 4 Ultra. Miniatures, figures and small parts. Free quotes, local collection or UK post."),
    "fdm": ("FDM 3D Printing in Bournemouth | Dank Prints",
            "Strong, fast FDM 3D printing in Bournemouth on Bambu Lab printers. Prototypes, replacement parts and multi-colour prints. Free quotes and UK delivery."),
    "neon": ("Custom LED Neon Signs in Bournemouth | Dank Prints",
             "Custom LED neon signs made in Bournemouth. Logos, names, wedding signs and quotes in any colour. Preview your sign online and get a free quote."),
    "custom": ("3D Design & Modelling in Bournemouth | Dank Prints",
               "3D design and modelling in Bournemouth. We turn sketches, photos and broken parts into print-ready files, then print them. Free fixed-price quotes."),
}
for _s in SERVICES:
    _s["title"], _s["desc"] = META[_s["key"]]
SVC = {s["key"]: s for s in SERVICES}

GENERAL_FAQS = [
    ("How much does 3D printing cost?", "Every job is quoted individually, so you only pay for what your job actually needs. Size, material, print time, quantity and finishing all affect the price. Send us your file or idea and we'll reply with one fixed price, usually within one working day."),
    ("How do I pay?", "Once you're happy with the quote, we'll send you a secure Stripe payment link. You can pay by card, Apple Pay or Google Pay. Your card details go to Stripe, never to us. Printing starts as soon as payment comes through."),
    ("Do I need a 3D file?", "No. A file (STL, 3MF, OBJ or STEP) speeds things up, but we can also work from links, sketches, photos or a broken original. See our <a href=\"/3d-design-modelling/\">3D design service</a>."),
    ("Resin or FDM: which do I need?", "Resin is best for small, highly detailed things like miniatures and figures. FDM is best for larger, stronger or functional parts, and multi-colour prints. If you're not sure, choose \"Not sure yet\" on the quote form and we'll recommend one."),
    ("How long will it take?", "Most resin and FDM jobs are ready in 2 to 7 working days after payment. Custom design takes 1 to 3 weeks and neon signs 2 to 3 weeks. Need it sooner? Tell us your deadline and we'll say honestly if we can hit it."),
    ("Can I collect, or do you post?", "Both. Collect for free in the Bournemouth and Poole area by arrangement, or we'll post anywhere in the UK by tracked delivery."),
    ("What won't you print?", "Weapons or weapon parts, anything illegal, and paid designs that have been shared without permission. We're also not the right shop for safety-critical or load-bearing parts."),
    ("Do you do bulk or business orders?", "Yes. Short runs of parts, branded merch, display stands and neon signage for shops and venues. Bigger batches bring the price per piece down."),
]

TICKETS = [
    ("0042", "40 goblins by Friday", "Resin", "Saturn 4 Ultra, tough resin", "Doable", "var(--green)", "-2deg"),
    ("0043", "The clip off a 2009 dishwasher", "Custom + FDM", "Measured, modelled, PETG", "Printed", "var(--blue)", "1.5deg"),
    ("0044", "My cat, but as a bust", "Custom + Resin", "Sculpted from 6 photos", "Very dank", "var(--pink)", "-1deg"),
    ("0045", "“But first, coffee” in pink", "Neon", "80 cm, script, dimmable", "Glowing", "var(--orange)", "2deg"),
    ("0046", "Helmet for a con in 3 weeks", "FDM", "Printed in 7 parts, PLA", "On it", "var(--green)", "-1.5deg"),
    ("0047", "A file that keeps failing", "Custom", "Repaired, wall thickness fixed", "Fixed", "var(--blue)", "1deg"),
]

STEPS = [
    ("Send the idea", "Fill in the quote form with a file, a link, a sketch or just a description.", "var(--blue)"),
    ("Get a fixed price", "We reply with one clear price and timeframe, usually within one working day.", "var(--green)"),
    ("Pay by Stripe link", "Happy with it? Pay through a secure Stripe link. Then we print.", "var(--yellow)"),
    ("Collect or we post", "Pick it up in Bournemouth or Poole, or get it posted anywhere in the UK.", "var(--pink)"),
]

# ---------------------------------------------------------------------------
# Schema helpers
# ---------------------------------------------------------------------------
BUSINESS_ID = f"{SITE}/#business"


def business_schema():
    return {
        "@type": "LocalBusiness",
        "@id": BUSINESS_ID,
        "name": NAME,
        "description": "Independent 3D printing studio in Bournemouth, Dorset. Resin 3D printing on an Elegoo Saturn 4 Ultra, FDM 3D printing on Bambu Lab printers, custom LED neon signs and 3D design and modelling. Local collection in Bournemouth and Poole, UK-wide delivery.",
        "url": f"{SITE}/",
        "logo": f"{SITE}/assets/img/logo.png",
        "image": f"{SITE}/assets/img/og.jpg",
        "email": EMAIL,
        "priceRange": "££",
        "currenciesAccepted": "GBP",
        "paymentAccepted": "Credit card, Debit card, Apple Pay, Google Pay",
        "address": {"@type": "PostalAddress", "addressLocality": TOWN,
                    "addressRegion": "Dorset", "addressCountry": "GB"},
        "areaServed": [{"@type": "City", "name": a} if a != "Dorset" else
                       {"@type": "AdministrativeArea", "name": a} for a in AREAS[:5]] +
                      [{"@type": "Country", "name": "United Kingdom"}],
        "knowsAbout": ["Resin 3D printing", "FDM 3D printing", "LED neon signs", "3D modelling",
                       "Tabletop miniatures", "Rapid prototyping", "Replacement parts", "Elegoo Saturn 4 Ultra", "Bambu Lab"],
        "hasOfferCatalog": {
            "@type": "OfferCatalog", "name": "Dank Prints services",
            "itemListElement": [{"@type": "Offer", "itemOffered": {"@id": f"{SITE}/{s['slug']}/#service"}} for s in SERVICES],
        },
    }


def website_schema():
    return {"@type": "WebSite", "@id": f"{SITE}/#website", "url": f"{SITE}/", "name": NAME,
            "publisher": {"@id": BUSINESS_ID}, "inLanguage": "en-GB"}


def crumbs_schema(items):
    return {"@type": "BreadcrumbList", "itemListElement": [
        {"@type": "ListItem", "position": i + 1, "name": n, "item": f"{SITE}{u}"} for i, (n, u) in enumerate(items)]}


def faq_schema(faqs):
    import re
    return {"@type": "FAQPage", "mainEntity": [
        {"@type": "Question", "name": q,
         "acceptedAnswer": {"@type": "Answer", "text": re.sub(r"<[^>]+>", "", a)}} for q, a in faqs]}


def ld(graph):
    data = {"@context": "https://schema.org", "@graph": graph}
    return f'<script type="application/ld+json">\n{json.dumps(data, indent=2, ensure_ascii=False)}\n</script>'


# ---------------------------------------------------------------------------
# Layout
# ---------------------------------------------------------------------------
def head(title, desc, path, schema, extra_fonts=""):
    url = f"{SITE}{path}"
    fonts = "family=Archivo:wdth,wght@62..125,400..800" + extra_fonts
    return f"""<!doctype html>
<html lang="en-GB" class="no-js">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{escape(title)}</title>
<meta name="description" content="{escape(desc)}">
<link rel="canonical" href="{url}">
<meta name="robots" content="index,follow,max-image-preview:large">
<meta name="theme-color" content="#C42A1A">
<meta name="geo.region" content="GB-BMH">
<meta name="geo.placename" content="Bournemouth">
<meta property="og:type" content="website">
<meta property="og:locale" content="en_GB">
<meta property="og:site_name" content="{NAME}">
<meta property="og:title" content="{escape(title)}">
<meta property="og:description" content="{escape(desc)}">
<meta property="og:url" content="{url}">
<meta property="og:image" content="{SITE}/assets/img/og.jpg">
<meta property="og:image:width" content="1200">
<meta property="og:image:height" content="630">
<meta property="og:image:alt" content="Dank Prints: 3D printing and neon signs in Bournemouth">
<meta name="twitter:card" content="summary_large_image">
<link rel="icon" href="/assets/img/favicon.svg" type="image/svg+xml">
<link rel="icon" href="/assets/img/favicon-32.png" sizes="32x32" type="image/png">
<link rel="apple-touch-icon" href="/assets/img/apple-touch-icon.png">
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link href="https://fonts.googleapis.com/css2?{fonts}&display=swap" rel="stylesheet">
<link rel="stylesheet" href="/assets/css/style.css?v={asset_version('assets/css/style.css')}">
<script>document.documentElement.classList.replace('no-js','js');</script>
{ld(schema)}
</head>
<body>
<a class="skip-link" href="#main">Skip to content</a>
"""


def header(active=""):
    items = []
    for s in SERVICES:
        cur = ' aria-current="page"' if active == s["key"] else ""
        items.append(f'<li><a href="/{s["slug"]}/"{cur}><span class="nav-dot" style="background:{COLOURS[s["key"]]}" aria-hidden="true"></span>{s["nav"]}<span class="visually-hidden"> {s["service_type"].lower()}</span></a></li>')
    faq_cur = ' aria-current="page"' if active == "faq" else ""
    return f"""<header class="site-header">
  <div class="wrap header-inner">
    <a class="brand" href="/" aria-label="Dank Prints home">
      {tag_svg("brand-tag")}<span class="brand-name">Prints</span>
    </a>
    <button class="nav-toggle" type="button" aria-expanded="false" aria-controls="site-nav">
      <span class="nav-toggle-bars" aria-hidden="true"><i></i><i></i><i></i></span>
      <span class="nav-toggle-label">Menu</span>
    </button>
    <nav class="site-nav" id="site-nav" aria-label="Main">
      <ul class="nav-list">
        {''.join(items)}
        <li><a href="/faq/"{faq_cur}>FAQ</a></li>
        <li><a class="btn btn--solid btn--sm" href="/quote/">Get a quote</a></li>
      </ul>
    </nav>
  </div>
</header>
"""


def low(t):
    """Lower-case a service name but keep the initials: 3D, LED, FDM."""
    return " ".join(w if w in ("3D", "LED", "FDM") else w.lower() for w in t.split())


def cta_band(service=None):
    q = f"/quote/?service={service['key']}" if service else "/quote/"
    what = low(service["service_type"]) if service else "your print"
    return f"""<section class="cta-band" aria-labelledby="cta-title">
  {sun_svg("cta-sun")}
  <div class="wrap">
    <div class="cta-card">
      <h2 class="h2 condensed" id="cta-title">Got an idea? Let's make it dank.</h2>
      <p class="lede">Tell us what you need and get a fixed price for {escape(what)}, usually within one working day. No account, no obligation.</p>
      <div class="btn-row">
        <a class="btn btn--solid" href="{q}">Get a free quote</a>
        <a class="btn btn--ghost" href="mailto:{EMAIL}">Email us</a>
      </div>
    </div>
  </div>
</section>
"""


def footer():
    svc = "".join(f'<li><a href="/{s["slug"]}/">{s["h1"].replace(" in Bournemouth", "")}</a></li>' for s in SERVICES)
    areas = ", ".join(AREAS[:-1])
    return f"""<footer class="site-footer">
  <div class="wrap">
    <div class="footer-grid">
      <div class="footer-brand">
        <p class="footer-tag">{tag_svg("brand-tag")}<span class="brand-name">Prints</span></p>
        <p class="muted measure">Resin and FDM 3D printing, custom LED neon signs and 3D design, made in Bournemouth, Dorset. Collection in Bournemouth and Poole, tracked delivery across the UK.</p>
      </div>
      <div>
        <h2>Services</h2>
        <ul>{svc}</ul>
      </div>
      <div>
        <h2>Help</h2>
        <ul>
          <li><a href="/quote/">Get a quote</a></li>
          <li><a href="/faq/">FAQ</a></li>
          <li><a href="/#how-it-works">How it works</a></li>
          <li><a href="/privacy/">Privacy</a></li>
        </ul>
      </div>
      <div>
        <h2>Say hello</h2>
        <ul>
          <li><a href="mailto:{EMAIL}">{EMAIL}</a></li>
          <li><a href="{INSTAGRAM}" rel="noopener">Instagram</a></li>
        </ul>
        <p class="muted" style="margin-top:var(--s-4)">Serving {areas} and the rest of Dorset.</p>
      </div>
    </div>
    <div class="footer-base">
      <p>&copy; {date.today().year} Dank Prints. Unreasonably good prints.</p>
      <p>Payments handled securely by Stripe.</p>
    </div>
  </div>
</footer>
<script src="/assets/js/main.js?v={asset_version('assets/js/main.js')}" defer></script>
</body>
</html>
"""


def write(path, html):
    out = ROOT / path.strip("/") / "index.html" if path != "/404.html" else ROOT / "404.html"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(html, encoding="utf-8")
    print("wrote", out.relative_to(ROOT.parent))


def faq_block(faqs, heading_id="faq-title", title="Questions people ask"):
    items = "".join(f"<details><summary>{escape(q)}</summary><div class=\"answer\"><p>{a}</p></div></details>" for q, a in faqs)
    return f'<h2 class="h2 condensed" id="{heading_id}">{title}</h2><div class="faq" style="margin-top:var(--s-6)">{items}</div>'


# ---------------------------------------------------------------------------
# Home
# ---------------------------------------------------------------------------
def home():
    tiles = "".join(
        f'<a class="tile" href="/{s["slug"]}/"><i class="led" aria-hidden="true"></i>'
        f'<span class="tile-name">{s["tile"]}</span><span class="tile-sub">{s["tile_sub"]}</span></a>'
        for s in SERVICES)
    tiles += (f'<a class="tile tile--go" href="/quote/">'
              f'<span class="tile-name">Get a fixed price</span><span class="tile-sub">Send a file, sketch or idea</span></a>')

    rows = ""
    for s in SERVICES:
        chips = "".join(f"<li>{escape(c)}</li>" for c in s["chips"])
        rows += f"""
<article class="service-row" style="--accent:{COLOURS[s['key']]}">
  <div class="service-row-media">{picture(s['key'])}</div>
  <div class="service-row-body">
    <h3 class="h2 condensed"><a href="/{s['slug']}/">{s['service_type']}</a></h3>
    <p class="lede">{escape(s['short'])}</p>
    <ul class="chips" aria-label="Key facts">{chips}</ul>
    <div class="btn-row">
      <a class="btn btn--ghost btn--sm" href="/{s['slug']}/">More on {s['nav'].lower() if s['key'] != 'fdm' else 'FDM'}<span class="visually-hidden"> {s['service_type'].lower()}</span></a>
      <a class="btn btn--solid btn--sm" href="/quote/?service={s['key']}">Quote this<span class="visually-hidden">: {s['service_type'].lower()}</span></a>
    </div>
  </div>
</article>"""

    tickets = "".join(f"""
<li class="ticket" style="--rot:{rot};--stamp:{col}">
  <div class="ticket-head"><span>Job #{num}</span><span>{svc}</span></div>
  <p class="ticket-req">{escape(req)}</p>
  <dl><dt>How</dt><dd>{escape(how)}</dd></dl>
  <span class="ticket-stamp" aria-label="Status: {escape(stamp)}">{escape(stamp)}</span>
</li>""" for num, req, svc, how, stamp, col, rot in TICKETS)

    steps = "".join(f"""
<li class="step" style="--accent:{c}"><span class="step-num" aria-hidden="true">{i + 1}</span>
<h3>{escape(t)}</h3><p>{escape(d)}</p></li>""" for i, (t, d, c) in enumerate(STEPS))

    areas = "".join(f"<li>{a}</li>" for a in AREAS)

    schema = [business_schema(), website_schema(),
              {"@type": "WebPage", "@id": f"{SITE}/#webpage", "url": f"{SITE}/",
               "name": "3D Printing & Neon Signs in Bournemouth | Dank Prints",
               "isPartOf": {"@id": f"{SITE}/#website"}, "about": {"@id": BUSINESS_ID}, "inLanguage": "en-GB"}]

    html = head("3D Printing & Neon Signs in Bournemouth | Dank Prints",
                "Bournemouth 3D printing studio. Resin minis, strong FDM parts, custom LED neon signs and 3D design. Free fixed-price quotes, Stripe payment, UK delivery.",
                "/", schema)
    html += header()
    html += f"""<main id="main">
<section class="hero" aria-labelledby="hero-title">
  <div class="wrap hero-grid">
    <div class="hero-copy">
      {tag_svg("tag", drip=True)}<i class="drip" aria-hidden="true"></i>
      <div class="hero-words">
        <h1 id="hero-title"><span class="visually-hidden">Dank Prints: </span>3D printing and neon signs, made to order in Bournemouth.</h1>
        <div class="btn-row">
          <a class="btn btn--solid" href="/quote/">Get a free quote</a>
          <a class="btn btn--ghost" href="#services">See what we print</a>
        </div>
      </div>
    </div>
    {printer_svg()}
  </div>
</section>
<div class="wrap device-wrap">
  <div class="device">
    <nav class="tiles" aria-label="Services">{tiles}</nav>
    <dl class="readout">
      <div><dt>Commissions</dt><dd><i class="led led--on" aria-hidden="true"></i>Open now</dd></div>
      <div><dt>Quotes back</dt><dd>Usually within a working day</dd></div>
      <div><dt>Collect from</dt><dd>Bournemouth &amp; Poole</dd></div>
      <div><dt>Post to</dt><dd>Anywhere in the UK</dd></div>
    </dl>
  </div>
</div>

<section class="section" id="services" aria-labelledby="services-title">
  <div class="wrap">
    <div class="section-head">
      <h2 class="display condensed" id="services-title">Four ways to get it made</h2>
      <p class="lede">Detail work in resin, strong parts in filament, glowing signs in LED neon, and design for anything that only exists in your head so far.</p>
    </div>
    <div class="service-rows">{rows}
    </div>
  </div>
</section>

<section class="section section--paper" aria-labelledby="tickets-title">
  <div class="wrap">
    <div class="section-head">
      <h2 class="display condensed" id="tickets-title">Yes, we'll print that</h2>
      <p class="lede">The kind of requests we love. If it's weird, specific or needed by Friday, send it over.</p>
    </div>
    <ul class="tickets">{tickets}
    </ul>
  </div>
</section>

<section class="section" id="how-it-works" aria-labelledby="how-title">
  <div class="wrap">
    <div class="section-head">
      <h2 class="display condensed" id="how-title">How it works</h2>
      <p class="lede">No accounts, no basket, no guessing at prices. You tell us the job, we tell you the price.</p>
    </div>
    <ol class="steps">{steps}
    </ol>
    <div class="pay-note">{icon('card')}<p><strong>Secure payment through Stripe.</strong> Pay by card, Apple Pay or Google Pay through a Stripe payment link. Your card details never touch our inbox.</p></div>
  </div>
</section>

<section class="section section--tight" aria-labelledby="local-title">
  <div class="wrap local">
    <div>
      <h2 class="display condensed" id="local-title">Made in Bournemouth. Posted anywhere.</h2>
      <p class="lede" style="margin-top:var(--s-5)">Dank Prints is a small, independent print studio on the Dorset coast, run by makers who spend far too much time on internet forums arguing about layer heights.</p>
      <p class="measure">Local? Collect your order for free in Bournemouth or Poole by arrangement. Further away? We post tracked across the UK, packed so nothing arrives in pieces.</p>
      <ul class="areas" aria-label="Areas we cover">{areas}</ul>
    </div>
    <aside class="dict" aria-label="Definition of dank">
      <p class="dict-word">dank</p>
      <p class="dict-pron">/daŋk/ adjective</p>
      <ol>
        <li><strong>Old meaning:</strong> damp and chilly, like a cellar. Not us.</li>
        <li><strong>Internet meaning:</strong> excellent, top tier, unreasonably good. As in a dank meme, or a dank print.</li>
        <li><strong>Our meaning:</strong> the print you show everyone the moment it arrives.</li>
      </ol>
    </aside>
  </div>
</section>

<section class="section section--paper" aria-labelledby="faq-title">
  <div class="wrap">
    {faq_block(GENERAL_FAQS[:5])}
    <p style="margin-top:var(--s-5)"><a class="text-link" href="/faq/">Read all the FAQs</a></p>
  </div>
</section>
</main>
"""
    html += cta_band() + footer()
    write("/", html)


# ---------------------------------------------------------------------------
# Service pages
# ---------------------------------------------------------------------------
NEON_LAB = """
<section class="section section--tight" aria-labelledby="lab-title">
  <div class="wrap">
    <div class="section-head">
      <h2 class="h2 condensed" id="lab-title">Try your sign</h2>
      <p class="lede">Type your words, pick a colour and see it glow. Then send it straight to us for a quote.</p>
    </div>
    <div class="neon-lab" id="neon-lab">
      <div class="neon-wall">
        <div class="neon-board"><span class="neon-text" id="neon-text" aria-live="polite">Stay dank</span></div>
        <span class="neon-size-tag" id="neon-size-tag">Approx. 60 × 20 cm</span>
      </div>
      <div class="neon-controls">
        <div class="field">
          <label for="neon-input">Your words</label>
          <input class="input" id="neon-input" type="text" maxlength="40" value="Stay dank" autocomplete="off">
          <span class="field-hint">Up to 40 characters. Logos are quoted from your file.</span>
        </div>
        <fieldset class="field">
          <legend class="fieldset-legend">Colour</legend>
          <div class="swatches">
            <label class="swatch"><input type="radio" name="neon-colour" value="#FF4FA3" checked><span style="--sw:#FF4FA3"></span><span class="visually-hidden">Hot pink</span></label>
            <label class="swatch"><input type="radio" name="neon-colour" value="#3DB8FF"><span style="--sw:#3DB8FF"></span><span class="visually-hidden">Ice blue</span></label>
            <label class="swatch"><input type="radio" name="neon-colour" value="#FFD23F"><span style="--sw:#FFD23F"></span><span class="visually-hidden">Warm yellow</span></label>
            <label class="swatch"><input type="radio" name="neon-colour" value="#7CFF6B"><span style="--sw:#7CFF6B"></span><span class="visually-hidden">Acid green</span></label>
            <label class="swatch"><input type="radio" name="neon-colour" value="#FF7A2F"><span style="--sw:#FF7A2F"></span><span class="visually-hidden">Orange</span></label>
            <label class="swatch"><input type="radio" name="neon-colour" value="#B36BFF"><span style="--sw:#B36BFF"></span><span class="visually-hidden">Purple</span></label>
            <label class="swatch"><input type="radio" name="neon-colour" value="#FFF4E0"><span style="--sw:#FFF4E0"></span><span class="visually-hidden">Warm white</span></label>
          </div>
        </fieldset>
        <fieldset class="field">
          <legend class="fieldset-legend">Lettering</legend>
          <div class="seg">
            <label><input type="radio" name="neon-font" value="rounded" checked><span>Rounded</span></label>
            <label><input type="radio" name="neon-font" value="script"><span>Script</span></label>
          </div>
        </fieldset>
        <div class="field">
          <label for="neon-width">Rough width: <output id="neon-width-out" for="neon-width">60 cm</output></label>
          <input id="neon-width" type="range" min="40" max="120" step="5" value="60">
        </div>
        <div class="btn-row">
          <a class="btn btn--solid" id="neon-quote" href="/quote/?service=neon">Quote this sign</a>
          <button class="btn btn--ghost" id="neon-power" type="button" aria-pressed="true">Switch it off</button>
        </div>
        <p class="field-hint">The preview is a guide. We'll send a proper mock-up to approve before we make anything.</p>
      </div>
    </div>
  </div>
</section>
"""


def service_page(s):
    path = f"/{s['slug']}/"
    acc = COLOURS[s["key"]]
    spec = "".join(f'<li style="--bullet:{acc}"><span><strong>{escape(k)}:</strong> {escape(v)}</span></li>' for k, v in s["spec"])
    goodfor = "".join(f"<li><strong>{escape(t)}</strong><span>{escape(d)}</span></li>" for t, d in s["goodfor"])
    shots = work_photos(s["key"])[1:]
    gallery = "".join(f'<figure class="plate" style="--ratio:1 / 1"><img src="{u}" alt="{escape(a)}" loading="lazy"></figure>' for u, a in shots)
    if gallery:  # only appears once there are real photos
        gallery = f"""
<section class="section section--tight" aria-labelledby="gal-title">
  <div class="wrap">
    <h2 class="h2 condensed" id="gal-title" style="margin-bottom:var(--s-6)">Recent work</h2>
    <div class="gallery">{gallery}</div>
  </div>
</section>"""
    others = [o for o in SERVICES if o["key"] != s["key"]]
    rel = "".join(f'<a class="tile" href="/{o["slug"]}/" ><i class="led" aria-hidden="true"></i><span class="tile-name">{o["tile"]}</span><span class="tile-sub">{o["tile_sub"]}</span></a>' for o in others)
    rel += f'<a class="tile tile--go" href="/quote/?service={s["key"]}"><span class="tile-name">Get a fixed price</span><span class="tile-sub">Send a file, sketch or idea</span></a>'

    mats = ""
    if s["materials"]:
        rows = "".join(f"<tr><th scope=\"row\">{escape(a)}</th><td>{escape(b)}</td><td>{escape(c)}</td></tr>" for a, b, c in s["materials"])
        mats = f"""
<section class="section section--tight" aria-labelledby="mat-title">
  <div class="wrap">
    <h2 class="h2 condensed" id="mat-title" style="margin-bottom:var(--s-5)">Materials</h2>
    <div class="table-wrap" role="region" aria-labelledby="mat-title" tabindex="0">
      <table class="mat-table">
        <thead><tr><th scope="col">Material</th><th scope="col">Best for</th><th scope="col">Good to know</th></tr></thead>
        <tbody>{rows}</tbody>
      </table>
    </div>
    <p class="muted" style="margin-top:var(--s-4)">Need something else, like a specific colour or engineering material? Ask in your quote request.</p>
  </div>
</section>"""

    schema = [
        business_schema(), website_schema(),
        {"@type": "Service", "@id": f"{SITE}{path}#service", "name": s["service_type"],
         "serviceType": s["service_type"], "description": s["desc"], "url": f"{SITE}{path}",
         "provider": {"@id": BUSINESS_ID},
         "areaServed": [{"@type": "City", "name": "Bournemouth"}, {"@type": "City", "name": "Poole"},
                        {"@type": "Country", "name": "United Kingdom"}],
         "offers": {"@type": "Offer", "priceCurrency": "GBP", "availability": "https://schema.org/InStock",
                    "description": "Fixed-price quote on request, paid by Stripe payment link"}},
        crumbs_schema([("Home", "/"), (s["service_type"], path)]),
        faq_schema(s["faqs"]),
    ]
    extra = "&family=Tilt+Neon&family=Yellowtail" if s["key"] == "neon" else ""
    html = head(s["title"], s["desc"], path, schema, extra)
    html += header(s["key"])
    html += f"""<main id="main" style="--accent:{acc}">
<div class="wrap crumbs"><nav aria-label="Breadcrumb"><ol><li><a href="/">Home</a></li><li aria-current="page">{s['service_type']}</li></ol></nav></div>
<section class="page-hero">
  <div class="wrap page-hero-grid">
    <div>
      <h1 class="condensed">{s['h1']}</h1>
      <p class="lede">{escape(s['lede'])}</p>
      <div class="btn-row">
        <a class="btn btn--solid" href="/quote/?service={s['key']}">Get a free quote</a>
        <a class="btn btn--ghost" href="#faq-title">Questions</a>
      </div>
    </div>
    <div class="spec">
      <p class="spec-title">Spec sheet</p>
      <ul class="spec-list">{spec}</ul>
    </div>
  </div>
</section>
{NEON_LAB if s['key'] == 'neon' else ''}
<section class="section section--tight">
  <div class="wrap two-col">
    <div class="prose measure">{s['body']}</div>
    <div>{picture(s['key'], '1 / 1')}</div>
  </div>
</section>

<section class="section section--tight" aria-labelledby="good-title">
  <div class="wrap">
    <h2 class="h2 condensed" id="good-title" style="margin-bottom:var(--s-6)">Good for</h2>
    <ul class="goodfor">{goodfor}</ul>
  </div>
</section>
{mats}{gallery}
<section class="section section--paper" aria-labelledby="faq-title">
  <div class="wrap">{faq_block(s['faqs'], title=s['nav'] + ' questions' if s['key'] != 'custom' else 'Design questions')}
  <p style="margin-top:var(--s-5)">More answers on the <a class="text-link" href="/faq/">FAQ page</a>, including <a class="text-link" href="/#how-it-works">how payment works</a>.</p></div>
</section>

<section class="section section--tight" aria-labelledby="rel-title">
  <div class="wrap">
    <h2 class="h2 condensed" id="rel-title">Also from the studio</h2>
    <nav class="tiles tiles--four" aria-label="Other services" style="margin-top:var(--s-6)">{rel}</nav>
  </div>
</section>
</main>
"""
    html += cta_band(s) + footer()
    write(path, html)


# ---------------------------------------------------------------------------
# FAQ, quote, privacy, 404
# ---------------------------------------------------------------------------
def faq_page():
    all_faqs = GENERAL_FAQS + [f for s in SERVICES for f in s["faqs"][:2]]
    schema = [business_schema(), website_schema(), crumbs_schema([("Home", "/"), ("FAQ", "/faq/")]), faq_schema(all_faqs)]
    html = head("3D Printing & Neon Sign FAQ | Dank Prints Bournemouth",
                "How pricing, Stripe payment, file types, turnaround and delivery work at Dank Prints, the Bournemouth 3D printing and neon sign studio.",
                "/faq/", schema)
    html += header("faq")
    groups = f"""
<section class="section section--tight"><div class="wrap">{faq_block(GENERAL_FAQS, 'faq-general', 'The basics')}</div></section>"""
    for s in SERVICES:
        groups += f"""
<section class="section section--tight" style="--accent:{COLOURS[s['key']]}"><div class="wrap">{faq_block(s['faqs'][:2], 'faq-' + s['key'], s['service_type'])}
<p style="margin-top:var(--s-4)"><a class="text-link" href="/{s['slug']}/">All about {low(s['service_type'])}</a></p></div></section>"""
    html += f"""<main id="main">
<div class="wrap crumbs"><nav aria-label="Breadcrumb"><ol><li><a href="/">Home</a></li><li aria-current="page">FAQ</li></ol></nav></div>
<section class="page-hero" style="--accent:var(--pink)">
  <div class="wrap">
    <h1 class="condensed">Questions, answered</h1>
    <p class="lede">Everything people usually ask before ordering a print or a neon sign. Can't find yours? <a class="text-link" href="mailto:{EMAIL}">Email us</a>.</p>
  </div>
</section>
{groups}
</main>
"""
    html += cta_band() + footer()
    write("/faq/", html)


def quote_page():
    schema = [business_schema(), website_schema(), crumbs_schema([("Home", "/"), ("Get a quote", "/quote/")]),
              {"@type": "ContactPage", "url": f"{SITE}/quote/", "name": "Get a 3D printing or neon sign quote", "about": {"@id": BUSINESS_ID}}]
    html = head("Get a Free 3D Printing Quote | Dank Prints Bournemouth",
                "Request a free fixed-price quote for 3D printing, neon signs or 3D design in Bournemouth. Reply usually within a working day, pay by Stripe link.",
                "/quote/", schema)
    html += header("quote")
    opts = "".join(f'<option value="{s["key"]}">{s["service_type"]}</option>' for s in SERVICES)
    html += f"""<main id="main">
<div class="wrap crumbs"><nav aria-label="Breadcrumb"><ol><li><a href="/">Home</a></li><li aria-current="page">Get a quote</li></ol></nav></div>
<section class="page-hero" style="--accent:var(--pink);padding-bottom:var(--s-6)">
  <div class="wrap">
    <h1 class="condensed">Get a free quote</h1>
    <p class="lede">Tell us about the job. We'll reply with a fixed price, a timeframe and a secure Stripe payment link, usually within one working day.</p>
  </div>
</section>
<section class="section" style="padding-top:0">
  <div class="wrap two-col">
    <div class="form-panel">
      <div class="form-status" id="form-status" role="status" tabindex="-1" hidden></div>
      <!-- TODO before launch: set data-endpoint to your form handler URL (Formspree, Web3Forms, Cloudflare Worker…). -->
      <form id="quote-form" class="form-grid" method="post" action="#" data-endpoint="" novalidate>
        <div class="field">
          <label for="q-name">Your name <span class="req" aria-hidden="true">*</span></label>
          <input class="input" id="q-name" name="name" type="text" autocomplete="name" required aria-describedby="q-name-error">
          <p class="field-error" id="q-name-error"></p>
        </div>
        <div class="field">
          <label for="q-email">Email <span class="req" aria-hidden="true">*</span></label>
          <input class="input" id="q-email" name="email" type="email" autocomplete="email" inputmode="email" required aria-describedby="q-email-hint q-email-error">
          <span class="field-hint" id="q-email-hint">Your quote and payment link come here.</span>
          <p class="field-error" id="q-email-error"></p>
        </div>
        <div class="field">
          <label for="q-service">What do you need? <span class="req" aria-hidden="true">*</span></label>
          <select class="select" id="q-service" name="service" required aria-describedby="q-service-error">
            <option value="">Choose a service</option>
            {opts}
            <option value="unsure">Not sure yet</option>
          </select>
          <p class="field-error" id="q-service-error"></p>
        </div>
        <div class="field">
          <label for="q-qty">How many?</label>
          <input class="input" id="q-qty" name="quantity" type="number" min="1" inputmode="numeric" value="1">
        </div>
        <div class="field span-2">
          <label for="q-details">Tell us about it <span class="req" aria-hidden="true">*</span></label>
          <textarea class="textarea" id="q-details" name="details" required minlength="10" aria-describedby="q-details-hint q-details-error"></textarea>
          <span class="field-hint" id="q-details-hint">What is it, roughly how big, what's it for? Any colours or materials in mind?</span>
          <p class="field-error" id="q-details-error"></p>
        </div>
        <div class="field span-2">
          <label for="q-link">Link to files or photos</label>
          <input class="input" id="q-link" name="file_link" type="url" inputmode="url" placeholder="https://" aria-describedby="q-link-hint">
          <span class="field-hint" id="q-link-hint">Google Drive, Dropbox, WeTransfer, Printables, Thingiverse… Or just say you'll email them.</span>
        </div>
        <div class="field">
          <label for="q-date">Need it by?</label>
          <input class="input" id="q-date" name="deadline" type="date">
        </div>
        <div class="field">
          <label for="q-delivery">Collection or delivery?</label>
          <select class="select" id="q-delivery" name="delivery">
            <option>Post it to me (UK)</option>
            <option>I'll collect (Bournemouth / Poole)</option>
            <option>Not sure yet</option>
          </select>
        </div>
        <div class="field span-2">
          <label class="check" for="q-consent"><input id="q-consent" name="consent" type="checkbox" required aria-describedby="q-consent-error"> <span>I'm happy for Dank Prints to use these details to reply to my request. See our <a class="text-link" href="/privacy/">privacy notice</a>.</span></label>
          <p class="field-error" id="q-consent-error"></p>
        </div>
        <div class="span-2">
          <button class="btn btn--solid" type="submit">Send my quote request</button>
        </div>
      </form>
    </div>
    <aside aria-labelledby="next-title">
      <h2 class="h3 condensed" id="next-title" style="margin-bottom:var(--s-5)">What happens next</h2>
      <ol class="side-steps">
        <li><span><strong>We check the job</strong>We look over your files or idea and ask if anything's unclear.</span></li>
        <li><span><strong>You get a fixed price</strong>One price, one timeframe, no surprises later.</span></li>
        <li><span><strong>Pay by Stripe link</strong>Card, Apple Pay or Google Pay. Printing starts once it's paid.</span></li>
        <li><span><strong>Collect or we post</strong>Free collection in Bournemouth and Poole, or tracked UK delivery.</span></li>
      </ol>
      <p class="muted" style="margin-top:var(--s-6)">Prefer email? Send the same details to <a class="text-link" href="mailto:{EMAIL}">{EMAIL}</a>.</p>
    </aside>
  </div>
</section>
</main>
"""
    html += footer()
    write("/quote/", html)


def privacy_page():
    schema = [business_schema(), website_schema(), crumbs_schema([("Home", "/"), ("Privacy", "/privacy/")])]
    html = head("Privacy Notice | Dank Prints", "How Dank Prints uses the details you send with a quote request, how payments are handled by Stripe, and your rights under UK GDPR.", "/privacy/", schema)
    html += header()
    html += f"""<main id="main">
<div class="wrap crumbs"><nav aria-label="Breadcrumb"><ol><li><a href="/">Home</a></li><li aria-current="page">Privacy</li></ol></nav></div>
<section class="page-hero" style="--accent:var(--blue)"><div class="wrap">
  <h1 class="condensed">Privacy notice</h1>
  <p class="lede">Short version: we only use your details to quote, make and deliver your order.</p>
</div></section>
<section class="section section--tight" style="padding-top:0"><div class="wrap prose measure">
  <p><strong>Draft for review. Have this checked before launch.</strong></p>
  <h2 class="h3 condensed">What we collect</h2>
  <p>When you request a quote we receive your name, email address, the details of your job, any links you share and, if you choose delivery, your postal address.</p>
  <h2 class="h3 condensed">Why</h2>
  <p>To reply to your request, send you a quote and payment link, make your order and deliver it. Our lawful basis is taking steps at your request before entering into a contract, and then performing that contract.</p>
  <h2 class="h3 condensed">Payments</h2>
  <p>Payments are processed by Stripe. We never see or store your full card details. Stripe's own privacy policy explains how it handles payment data.</p>
  <h2 class="h3 condensed">How long we keep it</h2>
  <p>We keep order records for as long as the law requires for tax and accounting, and delete quote requests that don't go ahead after 12 months.</p>
  <h2 class="h3 condensed">Your rights</h2>
  <p>You can ask to see, correct or delete your data at any time by emailing <a class="text-link" href="mailto:{EMAIL}">{EMAIL}</a>. You can also complain to the Information Commissioner's Office (ico.org.uk).</p>
  <h2 class="h3 condensed">Cookies</h2>
  <p>This site doesn't use tracking or advertising cookies. Fonts are loaded from Google Fonts.</p>
  <p class="muted">Last updated {date.today().strftime('%d %B %Y')}.</p>
</div></section>
</main>
"""
    html += footer()
    write("/privacy/", html)


def not_found():
    html = head("Page not found | Dank Prints", "This page doesn't exist.", "/404.html", [website_schema()])
    html = html.replace('<meta name="robots" content="index,follow,max-image-preview:large">', '<meta name="robots" content="noindex">')
    html += header()
    html += """<main id="main"><section class="nf"><div class="wrap">
  <p class="display condensed" aria-hidden="true">404</p>
  <h1 class="h2 condensed" style="margin:var(--s-4) 0">This page failed to print</h1>
  <p class="lede" style="margin-inline:auto">Spaghetti on the build plate. The page you're after doesn't exist or has moved.</p>
  <div class="btn-row" style="justify-content:center;margin-top:var(--s-5)"><a class="btn btn--solid" href="/">Back to the homepage</a><a class="btn btn--ghost" href="/quote/">Get a quote</a></div>
</div></section></main>
"""
    html += footer()
    write("/404.html", html)


# ---------------------------------------------------------------------------
# SEO files
# ---------------------------------------------------------------------------
def seo_files():
    urls = ["/"] + [f"/{s['slug']}/" for s in SERVICES] + ["/faq/", "/quote/", "/privacy/"]
    pri = {"/": "1.0", "/quote/": "0.8", "/faq/": "0.6", "/privacy/": "0.2"}
    sm = '<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n'
    for u in urls:
        sm += f"  <url><loc>{SITE}{u}</loc><lastmod>{TODAY}</lastmod><priority>{pri.get(u, '0.9')}</priority></url>\n"
    sm += "</urlset>\n"
    (ROOT / "sitemap.xml").write_text(sm)

    bots = ["GPTBot", "OAI-SearchBot", "ChatGPT-User", "ClaudeBot", "Claude-User", "Claude-SearchBot",
            "PerplexityBot", "Google-Extended", "Applebot-Extended"]
    robots = "User-agent: *\nAllow: /\n\n# AI assistants and answer engines are welcome to read and cite this site\n"
    robots += "".join(f"User-agent: {b}\nAllow: /\n" for b in bots)
    robots += f"\nSitemap: {SITE}/sitemap.xml\n"
    (ROOT / "robots.txt").write_text(robots)

    llms = f"""# {NAME}

> {NAME} is an independent 3D printing and custom neon sign studio in Bournemouth, Dorset, UK. It offers resin 3D printing (Elegoo Saturn 4 Ultra), FDM 3D printing (Bambu Lab, multi-colour), custom LED neon signs, and 3D design and modelling. Every job is quoted at a fixed price and paid through a Stripe payment link. Collection in Bournemouth and Poole, tracked delivery across the UK.

## Key facts
- Business: {NAME}, Bournemouth, Dorset, United Kingdom
- Email: {EMAIL}
- Ordering: request a free quote at {SITE}/quote/ ; reply usually within one working day with a fixed price and a Stripe payment link
- Payment: card, Apple Pay, Google Pay via Stripe
- Fulfilment: free local collection in Bournemouth and Poole by arrangement, or tracked UK delivery
- Areas served: {", ".join(AREAS)}, UK-wide by post

## Services
"""
    for s in SERVICES:
        llms += f"- [{s['service_type']}]({SITE}/{s['slug']}/): {s['short']}\n"
    llms += f"\n## Typical turnaround\n- Resin and FDM printing: 2 to 7 working days after payment\n- 3D design: 1 to 3 weeks\n- LED neon signs: 2 to 3 weeks\n\n## More\n- [FAQ]({SITE}/faq/)\n- [Get a quote]({SITE}/quote/)\n"
    (ROOT / "llms.txt").write_text(llms)

    # Cloudflare Pages / Netlify style 404 + headers
    (ROOT / "_headers").write_text("/assets/*\n  Cache-Control: public, max-age=86400\n/*\n  X-Content-Type-Options: nosniff\n  Referrer-Policy: strict-origin-when-cross-origin\n  Permissions-Policy: camera=(), microphone=(), geolocation=()\n")
    print("wrote sitemap.xml, robots.txt, llms.txt, _headers")


if __name__ == "__main__":
    home()
    for s in SERVICES:
        service_page(s)
    faq_page()
    quote_page()
    privacy_page()
    not_found()
    seo_files()
