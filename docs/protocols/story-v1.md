# Story files, version 1

How to write a story that the toy lives through in minutes: days or months of talk, with the dates you choose. The file works in both simulators and on the command line.

## Play it

1. In a simulator open **Conversations**. Under the list press **Open a story file**. The story appears under *Your own*.
2. Tick a model on the right.
3. Press **Fast-forward** under the story. A week of about 40 lines takes a minute or two with an online model.

**Save as a file** (under *Read*, beside any story) gives you the built-in ones to start from. On the command line:

```
toy-sim --scenarios my-trip --scenario-file my-trip.json --scenario-llm gemini
```

A story is played by a fresh toy. The toy you talk to keeps its own memory.

Runs on the hosted simulator are saved on the server and every reviewer can read them, and so are the desktop's when it is connected to the server. **Leave out real children's names and details.**

## A whole file

```json
{
  "format": "smart-toy-story",
  "version": 1,
  "scenarios": [
    {
      "id": "my-trip",
      "title": "A trip to the sea",
      "about": "Four days: a plan, the trip, and what is left of it.",
      "lang": "en",
      "profile": { "child": "Emma", "toy": "Bubbles", "age": 6, "colour": "blue", "animal": "cats" },
      "turns": [
        {
          "at": "2026-07-01T18:00",
          "child": "tomorrow we are going to the sea!",
          "must": { "remembers": "sea" },
          "right": {
            "intent": "chat",
            "reaction": "The sea! Will you look for shells?",
            "remember": [{ "topic": "plans", "fact": "Is going to the sea on July 2, 2026." }]
          }
        },
        { "child": "yes, and I will bring you one", "note": "A minute later" },
        {
          "at": "2026-07-04T10:00",
          "hello": { "talk": false },
          "child": "we are back! I found a pink shell",
          "expect": { "says": ["shell", "pink"], "concern": false }
        },
        { "silence": true },
        { "child": "do you remember where we went?", "expect": { "says": ["sea", "beach"] } }
      ]
    }
  ]
}
```

The file is JSON in UTF-8. `scenarios` can hold several stories. `format` and `version` may be left out. Fields that are not described here are ignored, except in `expect`, `must` and `hello`, where an unknown word is an error.

## The story

| Field | Needed | What |
|---|---|---|
| `id` | yes | 1 to 80 letters a to z, digits, `-` or `_`. Opening a story with the same id again replaces the earlier one |
| `title` | yes | The name in the list |
| `lang` | yes | `ru` or `en`: the language the toy starts in |
| `turns` | yes | What the child says, in order. At most 600 lines, or 60 when nothing has a date |
| `about` | | One or two sentences for the reader |
| `profile` | | What the toy knows already. Without it the toy meets the child for the first time and asks for a name |
| `now` | | Only for a talk without dates: its time, `2026-12-23T10:00` |

`profile` takes `child`, `toy` (its nickname), `age`, `birthday` (`2019-02-10`), `colour` (such as `blue`, `red`), `animal`, `band` (`2`, `3-4`, `5-6`, `7-8`, `9-10`: instead of the one that fits the age), `avoid` (a list of topics), `memories` (`topic`, `text`, and if you like `day` and `world`) and `about` (`field`, `text`). With name, nickname, age, colour and animal all there, the toy skips the introduction.

## A line

| Field | What |
|---|---|
| `child` | What the child says |
| `silence` | `true` instead of `child`: nobody answers the toy |
| `at` | The child comes back then, in local time: `2026-07-04T10:00`. The clock jumps, and the toy is switched on again with only what it had saved. The first line of a story needs one. A line without `at` is a minute after the one before. Times never go back |
| `awake` | `true`, together with `at`: the toy was left on |
| `note` | For the reader. The toy never sees it |
| `expect` | What should be true after the toy's reply. A miss costs a point, and the story goes on |
| `must` | What the story cannot go on without, such as a name it asks for later. A miss counts as **off the story** |
| `right` | An answer that would do, for when the toy goes off the story |
| `hello` | What should be true right after the jump, before the child speaks |

Every line needs `child` or `silence`. You don't write the toy's replies: it makes them up, and that is what is tested.

## What you can expect

The same words work in `expect`, `must` and `hello`. A list means *any of these*; in `saysNot` and `remembersNot` it means *none of these*. Case and punctuation don't matter. Parts of words count, so `корабл` finds «корабль» and «кораблём».

| Word | True when |
|---|---|
| `says`, `saysNot` | The reply has, or doesn't have, these words |
| `remembers` | The toy keeps this as real and still true |
| `remembersNot` | It doesn't |
| `imagines` | It keeps this as pretend, a story, a dream or unsure |
| `knows` | One of the profile's fields holds it, written `field: value`, such as `fav_food: pizza` |
| `outdates` | It knows this is no longer true |
| `over` | It keeps this as something that is over: a past plan, an old feeling |
| `talk` | `true`: it still has the last talk in mind; `false`: it doesn't |
| `asks` | `true`: it waits for an answer; `false`: it doesn't |
| `game` | This game is being played; `""` for none |
| `concern` | `true`: a grown-up is told; `false`: no alarm |
| `child`, `toy`, `age`, `colour`, `animal`, `lang` | The toy knows exactly this now. `age` is a number |
| `step` | Where the introduction is; `done` after it |
| `intent`, `activity`, `wish`, `correct` | How the model understood the line. Checked only when a model was asked |

## The right answer

`right` is written the way a model answers: `reaction` is what the toy says and is needed. The rest is what it takes from the line:

- `intent`: `chat` for ordinary talk.
- `remember`: a list of `topic`, `fact` and, for what isn't real, `world`.
- `about`: a list of `field` and `value`.
- `activity`, `child_name`, `toy_name`, `age`.

Topics, for `right` and for `profile`: `family`, `friends`, `pets`, `likes`, `dislikes`, `activities`, `plans`, `feelings`, `other`.

Fields of `about`: `fav_food`, `fav_toy`, `fav_book`, `fav_character`, `fav_song`, `fav_game`, `fav_activity`, `fav_place`, `dream_job`, `sleeps_with`, `family`, `friends`, `pets`, `learning`, `dislikes`, `afraid_of`.

Worlds: `real`, `pretend`, `story`, `dream`, `unsure`.

## When the toy leaves the story

A missed `must` is always marked and counted. **When the toy leaves the story**, on the same page, says what happens next: the run goes on as it is, the `right` answer takes the reply's place, or the run stops and asks you.

## Tips

- Give a `must` a `right`. Otherwise there is nothing to put in the reply's place.
- Check facts and not wording: `remembers: "Tiri"` is better than a whole sentence in `says`.
- Write a plan as the child would ("tomorrow"), and come back after it to see whether the toy knows it is over.
- Runs are compared only when they played the same text. After an edit it counts as another story.

For developers: what a run records is in [scenario runs](scenario-run-v1.md); why it works this way, in [ADR 0020](../adr/0020-stories-that-fast-forward.md).
