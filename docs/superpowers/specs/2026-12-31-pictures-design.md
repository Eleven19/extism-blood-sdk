# Design: pictures for the guides, and `llms.txt`

The guides get pictures with a small cast of characters, and AI agents get the documentation as plain text.

Status: implemented on 2026-12-31 (waiting for final approval of all 23 pictures). Damian selected the cast, the shaded
"drops" style, a harbor picture for the marketplace, and one SVG file for each picture with a shared cast. Text with "(my
call)" is a choice of the author.

## Why

The guides are correct, but they miss human personality. Damian: "Images help human users better grasp what's going on." No guide has a
picture, and two have a diagram made of text characters. The idea of the wall between a plug-in and its host is only on the home page.

AI agents also read the documentation. They find no `llms.txt`. The Markdown files on GitHub do not help them, because the site adds
the code to a guide, and on GitHub the code blocks are empty.

## Goals

- A reader sees in some seconds who talks to whom, in which order, and what goes wrong.
- The same characters come back from guide to guide, so that a reader knows them.
- A picture is correct in the same way as the text: it shows what the code does.
- An agent finds each guide from one address, and gets it with its code and with a description of its pictures.
- An author adds a picture with one SVG file and one line of Markdown.

## Non-goals

- A change in the packages `extism` and `extism.http`, or in the examples.
- Pictures in the API reference, and in the pages install, test, logging, examples, differences, troubleshooting and changelog. People
  look something up there, and a picture does not help.
- Animation, video, photographs, or pictures from an image generator (my call).
- Pictures that work on GitHub. The guides are for the site.
- A file `llms-full.txt` with all pages in one. The convention does not have it (my call).
- A new look for the site.

## Anti-goals

- A picture that only decorates. If it explains nothing, it does not go in.
- A picture that says something else than the text next to it.
- Jokes that a reader must understand to understand the subject.
- The logo of a company. Visa, PayPal and the others are only names in text, because the plug-ins are simulations.

## Approaches

**Pictures**

1. **One SVG file for each picture, and one shared file with the cast.** The site puts the drawing into the page. *Damian selected this.*
   It uses the fonts and colors of the site, and a change of a character changes all pictures. You cannot open a picture alone.
2. Blood code draws the pictures. The compiler checks them, but each small change of a drawing is a code change.
3. Complete image files. Any program opens them, but each has its own copy of the cast and the colors, and they become different.

**Style.** Damian saw three sketches: people drawn with lines, drops with faces, and a harbor. Damian selected the drops, plus a harbor picture
for the marketplace.

**`llms.txt`.** There is one sensible way: the site makes it from its list of pages. A file written by hand becomes old.

## The cast

Each character is the drop from `site/static/icon.svg`, with two eyes and a mouth.

| Character | Look | Who it is |
| --- | --- | --- |
| The host | Blue, with a dark cap that has a star | The program of the reader. In the marketplace, the program `market` |
| A plug-in | Red, without a hat. A thing next to it says what it does: a jet ski, a sailboat, a film, boxes, a card | One plug-in |
| Ada | Dark, with a sun hat | A customer. The guides already use the name |
| Ben | Gray, with glasses and a bow tie | A second customer, also in the guides already |

- **The color says the role.** Red is a plug-in and what it asks. Blue is the host and what it sends or answers. This is the rule at the
  top of `style.css`, and it stays. An arrow from the host to a plug-in is blue, and an arrow from a plug-in to the host is red.
- **The wall** is a thick dark line between the host and a plug-in. An arrow goes through it only at a gap, the hatch. Each plug-in has a
  room of its own. No arrow goes from one plug-in to another. The only exception is the picture `composed`, which shows the Component
  Model.
- **The face says the state:** ready, asleep (it waits, or it is too slow), broken (a plaster and closed eyes), sorry (it declines), and with
  a mask (it does not tell the truth).
- The drops have no arms. They have no gender, and the text gives them no pronoun.
- Labels are short. A label in the code font is a real name from the code, such as `hold`. A label in the text font is for people.

The sketch that Damian saw is the reference for the look: [2026-12-31-pictures-sketch.svg](2026-12-31-pictures-sketch.svg).

## The pictures

23 pictures on 20 pages. The names of the files are the first column. Each one stands next to the text that it explains, and not always at the
top. The builder can move the parts of a picture, but the content of the last column must be there.

| Picture | Page | It shows |
| --- | --- | --- |
| `first-call` | start | The host gives a text to the plug-in `count_vowels` through the hatch, and gets JSON back. It introduces the host, the plug-in and the wall |
| `provide` | blood | A function has three empty places, `Wasmtime`, `Http` and `Log`, from its `needs`. `provide` at the start of a program fills them. A test can fill them with other things |
| `after-failure` | calls | Left: after an error such as `Plugin`, the same plug-in continues and keeps its memory. Right: after `Trap`, a new instance takes its place. Config and variables stay in both |
| `config-variables` | manifest | The config is a sign that the host writes and the plug-in only reads. The variables are a notebook of the plug-in, which the host cannot read |
| `closure` | host-functions | `loud` asks `shout("hello")`. The closure of the host uses its service `Voice`, and answers `"HELLO"` |
| `allowed-hosts` | http | The plug-in asks for two servers. The host has a list. It sends the first request itself. The second server is not in the list: the call ends with `HttpNotAllowed`, and no answer goes back to the plug-in |
| `limits` | limits | A room with a clock (`with_timeout_ms`) and a ceiling (`with_max_pages`). A plug-in that runs in a circle is stopped |
| `tasks` | tasks | Two tasks, each with a plug-in of its own, work at the same time. Two tasks at one plug-in: the compiler refuses it |
| `turns` | how-it-works | The program and the worker on a time line, for the six steps of "One call". One is awake, and the other one sleeps. The worker thread runs the plug-in, so it has the red drop. This picture has two lanes and no wall, because the worker also does work of the SDK |
| `pair` | pair | One workspace with two packages. The plug-in becomes a Wasm module, and the host a program. They agree on `hello` and on bytes |
| `harbor` | marketplace | The harbor scene, see below |
| `booking` | marketplace | Replaces the text diagram. Ada books a jet ski: 1 `book`, 2 `hold`, 3 `take`, 4 `charge`, 5 `pay`, and the receipt that comes back. All through the host |
| `who-writes` | contract | The fields of `Payment`, as a form. Only `what` comes from the rental plug-in. The host writes `key`, `seller`, `customer`, `fields` and `cents`. The plug-in also said a price, and the host only compares it with its own |
| `layers` | kit | On top is the code of the author, which asks `hold` and `charge` of `market.pdk`. Under the lid of the kit are the parts that the author does not see: the JSON, `extism_pdk`, which stores it in a block, and `imports.c`, which goes through the wall |
| `rental-steps` | rental | `find_offer`, `hold`, `charge`, booked. Each step has a way out to "refused" |
| `one-inventory` | shared | The sailboats and the jet skis use one inventory, through the host. The host writes `jetskis/sport` where the plug-in said `sport`. The videos have no stock and do not use it |
| `one-module` | choices | One module `card.wasm` and four configs become four plug-ins, each in its own room |
| `time` | failures | Bars of time: the 5 seconds of the rental contain the 1 second of the inventory and the 1 second of the payment |
| `undo` | failures | The payment plug-in kept the money and sleeps. The host goes back through its list, the last step first: `refund`, then `release` |
| `who-sees` | trust | The order of Ada has a name, a licence and a card number. The rental gets the name and the licence, and the payment gets the name and the card number. The inventory gets none of them, only the key and the item |
| `versions` | versions | A plug-in with version 2 comes to a host that accepts 1. The host reads the number first, and does not use the plug-in. The other plug-ins work |
| `composed` | components | Left: two components that are connected directly, in one file. Right: two plug-ins that use each other through the host |
| `each-step` | components | Replaces the text diagram: the host calls `quote`, `take`, `pay` and `confirm`, one after the other |

If a picture and the code disagree, the code is correct. The builder checks each name, number and arrow against the source that the page shows,
and changes this table if it is wrong.

### The harbor

It opens the page "The marketplace". The three rental plug-ins are huts on a pier, each with one window, and the drop of the plug-in looks out
of it. The host stands in a blue kiosk between the customers and the huts. The inventory is a shed with boxes. The payment plug-ins are one row
of seven small windows below one sign, "Payments", without their names, which would be too small on a phone. Ada and Ben wait at the kiosk. The scene has three more colors: sand, sea and wood. No other picture uses
them. The scene shows the place and has few labels, and `booking` below it shows the order of the calls.

## How a picture gets into a page

- The pictures are in `docs/pictures/NAME.svg`. The cast and the things (jet ski, boxes, card, notebook, clock) are `symbol` elements in
  `docs/pictures/cast.svg`.
- A guide uses `![DESCRIPTION](pictures/NAME.svg)`, in a paragraph of its own. Blood's `md` makes an `img` of that. The site
  replaces it with a `figure` that contains the drawing, with `role="img"` and the description as its label.
- The site adds to a page only the symbols of the cast that its pictures use, one time.
- A picture has no color, font or size of text of its own. It uses classes, and `style.css` gives them their values, also for the dark mode.
- A picture is at most 600 units wide, and as wide as the text at most. On a phone with 360 pixels, no text is smaller than 10.5 pixels, and
  nobody has to scroll a picture sideways. The text is larger on a phone than on a large screen, through `style.css`, and each picture has the
  space for the larger text. Thus a picture on a large screen looks like the sketch (my call).

The build stops, and names the page or the file, if:

- a picture is not there, or nobody uses it;
- the description is empty;
- a picture uses a symbol that the cast does not have;
- a picture has a color, a `style`, a `script`, a link to another file, or an `id` of its own.

## The descriptions

The description is all that a person with a screen reader and an agent get. It says what occurs, in the order in which it occurs, in one to five
sentences. It does not start with "Picture of". For `booking` and `each-step`, it has each step and each name.

## The text of the guides

- The rules for the text stay: Simplified Technical English, and code only from files.
- The two text diagrams go away.
- A guide says in its text what the reader must see in a picture, in one sentence at most.
- In the section "Build an application", Ada and Ben come into the text where they make an example easier to follow. No facts change, and no
  guide becomes longer by more than some lines.
- `scripts/market.sh` and `scripts/readme_test.sh` read some guides. They must pass without a change of what they check.

## `llms.txt` and the Markdown pages

The convention is <https://llmstxt.org>, version 2.1, read on 2026-12-31.

**`llms.txt`**, next to the home page:

1. `# extism-blood-sdk`.
2. One quoted sentence that says what it is.
3. Some lines with facts that an agent needs first: the version of this package and of Blood, the systems it works on, that it is
   experimental, that each guide has complete code, and that the marketplace does not use real payments.
4. One `##` section for each group of pages in the navigation, with a line `- [title](slug/index.html.md): summary` for each page. These are the
   titles and the summaries that the site has already.
5. `## Related`, with the PDK, the repository and Extism.

The links are relative, so they are correct on each server (my call).

**A Markdown version of each page** in the navigation, at `SLUG/index.html.md`, also for the reference and the changelog:

- Each code block that names a file contains its code, and keeps the name of the file on its first line.
- A picture becomes a paragraph: `Picture: DESCRIPTION`.
- A link to another page goes to the Markdown version of that page, and keeps its heading.
- `{version}` is replaced.

**So that agents find them:** each HTML page has `<link rel="describedby" type="text/plain" href=".../llms.txt">`, and each page with a Markdown version
has `<link rel="alternate" type="text/markdown" href="...">`. The footer has a link "For AI agents: llms.txt", and the README has one line.

The check of links also reads `llms.txt` and the Markdown pages.

## How we know that it is good

- Tests of the site for each rule above, first red and then green. The present tests stay.
- The author looks at each picture in the site: light and dark, at 1280 and at 360 pixels.
- The author compares each picture with the code that its page shows.
- A fresh reviewer reads the branch. The reviewer gets the pictures as images also.
- An agent that gets only the address of `llms.txt` finds the answer to three questions, for example "How do I stop a plug-in that is too slow?".
- **Damian approves the pictures two times** (my call). First the three pictures `first-call`, `booking` and `harbor`: the drawing of the others
  waits for that, and the work on the site and on `llms.txt` continues. Then all of them, before the pull request.
- CI passes on both systems. After the merge, `llms.txt` and one Markdown page load from the public site.

## What is left to the builder

- The names of the classes and of the functions in the site program.
- The layout of each picture, inside the rules above.
- The order of the work, except that the three first pictures come first.
