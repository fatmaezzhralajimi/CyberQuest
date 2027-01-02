---
name: CyberQuest
description: A capture-the-flag game as a board of coloured tiles, made to be projected.
colors:
  encre: "#141a2e"
  encre-douce: "#515c78"
  papier: "#ffffff"
  fond: "#e9eef7"
  trait: "#7c88a3"
  filet: "#d5dceb"
  erreur: "#b3261e"
  succes: "#0a6b46"
  web: "#d2372c"
  crypto: "#2457e6"
  reverse: "#0a7a50"
  ajoutee-1: "#7a35c9"
  ajoutee-2: "#9a4a00"
  ajoutee-3: "#0b6a7c"
  ajoutee-4: "#b01f68"
typography:
  display:
    fontFamily: "Segoe UI Variable Display, Segoe UI, system-ui, sans-serif"
    fontSize: "6rem"
    fontWeight: 800
    lineHeight: 0.95
  headline:
    fontFamily: "Segoe UI Variable Display, Segoe UI, system-ui, sans-serif"
    fontSize: "3rem"
    fontWeight: 800
    lineHeight: 1.05
  title:
    fontFamily: "Segoe UI Variable Display, Segoe UI, system-ui, sans-serif"
    fontSize: "1.85rem"
    fontWeight: 800
    lineHeight: 1.08
  body:
    fontFamily: "Segoe UI Variable Display, Segoe UI, system-ui, sans-serif"
    fontSize: "1rem"
    fontWeight: 400
    lineHeight: 1.4
  code:
    fontFamily: "Cascadia Mono, Consolas, Menlo, monospace"
    fontSize: "1.15rem"
    fontWeight: 400
    lineHeight: 1.35
rounded:
  control: "0.6rem"
  panel: "0.8rem"
  pill: "2rem"
spacing:
  gap: "1rem"
  panel: "2rem"
  page: "1.6rem"
components:
  tile:
    backgroundColor: "{colors.crypto}"
    textColor: "{colors.papier}"
    rounded: "{rounded.panel}"
  button-primary:
    backgroundColor: "{colors.encre}"
    textColor: "{colors.papier}"
    rounded: "{rounded.control}"
  input:
    backgroundColor: "{colors.papier}"
    textColor: "{colors.encre}"
    rounded: "{rounded.control}"
---

# Design System: CyberQuest

## Overview

The game is a board of large coloured tiles, like a quiz game played in class. The owner chose this look from three drawn proposals, after turning down an orange orienteering map: do not bring that one back.

The values live in `web/style.css`; this file explains them.

## Colors

- **A strong colour means one thing: the category of a challenge.** Web is red, Crypto blue, Reverse green. A category added by the administrator takes one of the four next colours (`teinte()` in `app.js`); after seven categories, colours repeat.
- Everything else is ink, white and pale blue-grey: navigation, scores, leaderboard, administration.
- White text on a category colour is at least 4.8:1, and at least 3:1 where it crosses the drawn icon, so only large text may cross it.
- Red and green are also used for the error and success messages, always with words.

## Typography

Segoe UI Variable ships with Windows 11; other systems fall back to their own sans. Nothing is downloaded, so the pages work offline. Monospace is only for flags and file contents.

Every size is in `rem`, and the root size follows the screen (16 px on a phone, about 18 px at 1280x720, about 24 px at 1920x1080). That is what makes the page readable on a projector: change the root, not individual sizes.

## Layout

Three columns of tiles, two below 56rem, one below 40rem. Six tiles fill a 16:9 screen without scrolling. An open challenge replaces the board.

## Elevation & Depth

None. Flat colour on a pale ground; no shadows.

## Shapes

Rounded corners everywhere, pills for the current page and the score.

## Components

- **Tile**: title, category and difficulty, points, and the category's icon cropped by the corner. Unknown categories get a magnifying glass.
- **Captured tile**: gives its colour back. It turns white, keeps its tinted text, and shows a flag and the word "Capturé".
- **Open challenge**: a banner in the category colour, then the file, the hints and the flag field on white. The field keeps a grey border: in the red of Web it would look like an error.
- **Capture**: the only animated moment, 0.9 s, on a correct flag. The colour floods the panel from the corner, the flag unrolls, and the score changes. It is removed when the system asks for reduced motion.
- **Leaderboard**: the leader's row is ink with a larger score; the player's own row is pale and marked "(vous)".

## Do's and Don'ts

- Do keep strong colours for categories.
- Do keep flags masked on the administration page: it may be projected.
- Do keep the capture the largest thing on the page when it happens.
- Don't add a second decorative animation.
- Don't add shadows or gradients to the tiles.
