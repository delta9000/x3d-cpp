---
title: Allow or refuse what a world asks
summary: Answer the questions X3D Browser puts above a world, choose the web sites every world may load from, and take an answer back.
tags: [how-to, desktop-browser, permissions]
updated: 2026-12-25
related:
  - ../reference/desktop-browser.md
  - use-the-desktop-browser.md
---

# Allow or refuse what a world asks

A world can read the files beside its own and load from its own web site. Before it does more, X3D Browser
asks in a row above the world. The world runs meanwhile, without the files it asks about.

## Answer the question

| The world wants to | Say yes when |
|---|---|
| Read the files in and below a folder | You know the folder and what is in it. The world may read all of it |
| Load files from another site | You trust that site. It learns your network address, as from any web page |
| Open a web page, a new tab or an email | You want to go there or write to that person. The row shows the address |
| Hear your microphone | The world is about sound that you make |
| Send and receive DIS messages | You take part in that exercise |

The row has three buttons:

- **Allow**, or **Open in the web browser** and the like, holds until the world is loaded again. For a page or an email it
  holds once.
- **Always** also holds the next time, for this file or for every world from the same site.
- **No** holds until the world is loaded again.

To change a **No**, press Ctrl+R, or Cmd+R on macOS. The world loads again and asks again.

## Choose the sites for every world

Open **Settings…** in the menu ☰. Under **Files from other web sites**:

1. Leave **Ask** on to be asked about each site that is not in the list.
2. Write the sites that no world has to ask about into the field, such as `example.com` or `*.example.com` for all
   names below it.
3. To load from those sites and no others, choose **Only from the sites below**. **Allow all** ends the questions.

The settings hold at once for what a world asks for from then on. Load the world again for what it has missed.

## Take an answer back

**Settings…** lists every **Always** under **What worlds may do without asking**. Press **Remove** beside one,
and load the world again.

## When parts of a world are missing

Click **Messages**, below the world. It names each file that did not load.

| Message | What to do |
|---|---|
| `this world may not load from` a site | Load the world again and allow the site. If there is no question, the settings are at **Only from the sites below** |
| `outside the world's folder` | Load the world again and allow the folder |

The [reference](../reference/desktop-browser.md#what-a-world-may-reach) has every rule and limit.
