# Dank Prints site (restyle)

- Edit words in `build.py`, then run `python build.py`. It rewrites the pages in `site`.
- Colours and layout: `site/assets/css/style.css`.
- Photos: put them in `site/assets/img/work`, named like `resin-1-painted-dragon.jpg`
  (service, number, description), then run `python build.py`. Services: `resin`, `fdm`, `neon`, `custom`.
  Photo 1 replaces that service's drawing. Photos 2 and up appear under "Recent work".
- Preview: `python -m http.server 8765 --directory site`, then open http://localhost:8765
