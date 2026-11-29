# Case studies

What particular games do with the PC speaker. Each game has a page of its own: how it drives the
speaker, what ReBeep makes of that, and what still differs.

| Game | Case study | Profile | What it showed |
|---|---|---|---|
| Grand Prix Circuit (Accolade) | [GPC](gpc-case-study.md) | [`GPC/`](../../src/factory/profiles/GPC/) | Screens told apart by a control word and the first note after it. Effects mixed into a game's own sound, each counted only in a window that rules open and close (`WHILE=`). A sound that lands as a new note or a change, whichever slot it falls in (`PITCH`). A song that shares a pitch with an effect |
| Space Quest I (Sierra) | [SQ1](sq1-case-study.md) | — | A game that sends `B6h` before each count it loads, so a control word tells no part from another. A remake that comes set to a sound card, with a speaker driver beside it |

The rules named here, such as `WHILE=` and `PITCH`, are explained in
[writing a game profile](../guide/profiles.md).
