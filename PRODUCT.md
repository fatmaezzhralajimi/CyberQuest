<!-- impeccable:product-schema 1 -->

## Platform

web

## Users

Students playing a small capture-the-flag game on their own computer, and an administrator who manages the challenges. The web interface is mainly shown to a class or a jury on a projector.

## Product Purpose

CyberQuest teaches basic security skills (web, crypto, reverse). Each challenge hides a flag in the form `CTF{...}`; finding it earns points. Success: a player solves challenges, and the audience can follow the score from the back of the room.

## Operating Context

Everything runs locally. The same game exists in the terminal (`main.c`) and in the browser (`web.c` + `web/`). Both share the same data files, so a score won in one appears in the other.

## Capabilities and Constraints

- Players: sign up, log in by name only, search and filter challenges, read or download the attached file, ask for hints, submit a flag, see the leaderboard.
- Administrator: password required each time the page is opened; adds and edits challenges.
- C99, no dependency. The pages are plain HTML, CSS and JavaScript, served only on 127.0.0.1, and must work offline.
- All text is in French. Terms: défi, flag, indice, pseudo, classement.

## Brand Commitments

The name is CyberQuest. The look is a board of coloured tiles, one colour per category, chosen by the project owner from drawn proposals.

## Evidence on Hand

Six challenges with their files in `challenges/`. There are no testimonials, user numbers or partners; do not invent any.

## Product Principles

1. The terminal stays a full way to play.
2. A flag is never sent to the page before the administrator has logged in.
3. The capture of a flag is the moment to show.
4. Readable on a projector first, usable on a phone.
