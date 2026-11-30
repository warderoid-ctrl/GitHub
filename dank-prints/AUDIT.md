# Dank Prints: pre-launch audit

Build date: 24 Nov 2026. Status: **review build, not deployed.**

Preview locally:

```bash
cd "/Users/richardtarr/Documents - Local/Websites/dank-prints" && python3 build.py && python3 -m http.server 8765 --directory site
```

Then open http://localhost:8765. Copy lives in `build.py`; styles in `site/assets/css/style.css`; behaviour in `site/assets/js/main.js`. Re-run `python3 build.py` after editing copy.

---

## 1. What's built

| URL | Purpose | Target search |
|---|---|---|
| `/` | Home: hero, 4 services, job tickets, how it works, local, FAQ | 3D printing Bournemouth, neon signs Bournemouth |
| `/resin-3d-printing/` | Resin service (Saturn 4 Ultra) | resin 3D printing Bournemouth, miniature printing |
| `/fdm-3d-printing/` | FDM service (Bambu Lab) | 3D printing service Bournemouth/Poole, replacement parts |
| `/neon-signs/` | LED neon, with a live sign previewer | custom neon signs Bournemouth/Dorset |
| `/3d-design-modelling/` | Custom design, one-offs, STL repair | 3D design/modelling Bournemouth |
| `/faq/` | Grouped FAQs | long-tail questions, AI answer engines |
| `/quote/` | Quote form (the one conversion point) | n/a |
| `/privacy/` | UK GDPR notice (draft) | n/a |
| `/404.html` | "This page failed to print" | noindex |

Plus `sitemap.xml`, `robots.txt` (AI crawlers allowed), `llms.txt`, `_headers` (Cloudflare Pages/Netlify).

**Design direction:** the Commodore poster sets the structure (black, cream, five-band rainbow, spec-sheet panels, colour key tiles, giant condensed type). The Nexa ref brings the sticker energy (die-cut logo sticker, a "Certified dank" starburst, bubbly Bagel Fat One on the job tickets). "Dank" is used in its internet sense (unreasonably good), spelled out in the hero definition and the dictionary panel. Each service has its own stripe colour all through the site: resin blue, FDM green, neon yellow, custom orange, quote pink.

**Payment flow (as agreed):** quote first. No prices on the site. Customer requests a quote → gets a fixed price + Stripe payment link by email → pays → print. This is explained in "How it works", the FAQ and beside the form.

---

## 2. Placeholders to confirm with your friend (blocking launch)

| # | Item | Where | Current value |
|---|---|---|---|
| 1 | **Domain** | `build.py` → `SITE` | `https://dankprints.co.uk` (also on the OG image) |
| 2 | **Email** | `build.py` → `EMAIL` and the `main.js` error message | `hello@dankprints.co.uk` |
| 3 | **Instagram / socials** | `build.py` → `INSTAGRAM` (footer only, deliberately kept out of schema) | `instagram.com/dankprints` |
| 4 | **Form endpoint** | `data-endpoint` on `#quote-form` in `build.py` | empty, so the form runs in **demo mode** and says so on submit |
| 5 | **Saturn 4 Ultra: 12K or 16K?** | Resin spec sheet + copy | Written as 12K, ~218 × 122 × 220 mm. The 16K version is slightly smaller. |
| 6 | **Which Bambu Lab model?** | FDM spec sheet | "Up to 256 mm cube" fits A1/P1S/X1C. A1 mini is 180 mm, H2D is bigger. Also confirm the AMS is installed (multi-colour copy depends on it). |
| 7 | **Neon: LED flex or glass?** | Neon page | Written as LED neon flex on acrylic, indoor, 40–120 cm, 12V with dimmer. Confirm, and that they make these in-house rather than outsourcing. |
| 8 | **Turnaround times** | Spec sheets, FAQ, llms.txt | Resin 3–7 days, FDM 2–5, design 1–3 weeks, neon 2–3 weeks |
| 9 | **"Quote within one working day" promise** | Hero console, form, CTAs | Only keep if they can actually hit it |
| 10 | **Free local collection** | Several places | Bournemouth & Poole "by arrangement". Is there an address? If so, add it to the schema (big local SEO win) |
| 11 | **Materials offered** | Resin + FDM tables | Standard / ABS-like / water-washable / clear resin; PLA, PETG, TPU, silk/matte PLA |
| 12 | **Painting/finishing** | Resin FAQ | Says "unpainted as standard, ask about priming/painting" |
| 13 | **Owner name / about** | Home "Made in Bournemouth" section | Written as "we", no names. A real name and face builds trust and E-E-A-T |
| 14 | **Privacy notice** | `/privacy/` | Draft. Get it checked; the 12-month retention figure is my guess |

## 3. Assets needed

- **Photos** (every placeholder block says what shot it wants): 4 service hero shots, 3 gallery shots per service, 1 tall shot per service page. Real work beats stock here.
- **Logo**: only a 614 px screenshot exists, with a white background. Ask for the original file or a vector. The site shows it as a die-cut sticker so the white edge reads as intentional. If you want the logo adjusted to match the site (cream lettering, the rainbow stripes under the platform), that should be a proper redraw.
- **Favicon**: an SVG smiley in brand colours (`assets/img/favicon.svg`) plus PNG fallbacks cut from the logo.

## 4. SEO checklist

Done:
- [x] One H1 per page, keyword plus location ("Resin 3D printing in Bournemouth")
- [x] Titles 44–57 characters, descriptions 130–153 (inside Google's limits)
- [x] Canonical, Open Graph, Twitter card, `og.jpg` (1200 × 630), `en-GB`, geo meta
- [x] JSON-LD: `LocalBusiness` (service-area), `WebSite`, a `Service` per page, `BreadcrumbList`, `FAQPage`, `OfferCatalog`. All parse.
- [x] Clean URLs, sitemap, robots, llms.txt for AI answer engines
- [x] Internal linking: services cross-link (resin ↔ FDM ↔ design), related-service tiles, FAQ ↔ services
- [x] Areas served listed in copy and schema (Bournemouth, Poole, Christchurch, Wimborne, Ferndown +)
- [x] Cache-busted CSS/JS (`?v=hash`)

To do at launch:
- [ ] Create a **Google Business Profile** (service-area business, hide address if home-based). This matters more than anything on the page for "near me" searches.
- [ ] Submit the sitemap in Google Search Console and Bing Webmaster Tools
- [ ] Add real photos with descriptive filenames and alt text, as WebP, under 200 KB each
- [ ] Ask the first customers for Google reviews, then show them on the site (I didn't write fake testimonials)
- [ ] Note: Google only shows FAQ rich results for gov/health sites now. The FAQ schema still helps AI answers and understanding.
- [ ] Optional later: a "Projects" page/blog (one short post per job) for long-tail traffic, e.g. "custom D&D minis Bournemouth"

## 5. UX / accessibility checklist

Done and tested in the browser (1440 px desktop and 375 px mobile):
- [x] No horizontal scroll at 375 px; mobile menu opens/closes, Esc closes it
- [x] Skip link, visible yellow focus rings, 44 px+ tap targets
- [x] Text contrast: cream on black about 16:1, black on every tile colour 4.8:1 or better
- [x] Reduced motion respected (the hero entrance and starburst spin switch off)
- [x] Form: visible labels, helper text, inline errors under each field, an error summary, focus moves to the first problem, `autocomplete` set
- [x] Neon previewer → "Quote this sign" carries the text, colour, lettering and width into the quote form
- [x] No console errors

Not yet tested:
- [ ] Real screen reader pass (VoiceOver) and Safari/iOS. I tested in Chromium only.
- [ ] Lighthouse/PageSpeed once it's deployed with real images
- [ ] Fonts come from Google Fonts. Self-host them for speed and privacy if you like.

## 6. Questions for the critique

1. **The hero "3D" block.** It mirrors the poster's giant "64". Does it earn its space, or should the logo sticker sit bigger in its place?
2. **Tone.** The jokes are kept to a few spots: the dictionary definition, job tickets, the 404, "Certified dank". More meme, or less?
3. **Job tickets.** These are example requests, not real orders, and they're labelled as the *kind* of request they love. Swap in real jobs once they exist.
4. **No prices at all.** Quote-first was the brief. Even one "minis from £X" anchor usually lifts enquiries. Worth asking your friend.
5. **Stripe.** When they're ready, a few fixed-price products (e.g. a "standard 32 mm mini" or a "40 cm name sign") could get direct Stripe Payment Links beside the quote route.
6. **Spelling.** It's **Bambu Lab** (not "Bamboo Labs"). The site uses the correct name.
