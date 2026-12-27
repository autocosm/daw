# Mastering

[Documentation](README.md) · [User guide](daw-user-guide.pdf), page 22 · [Developer notes](development/export-and-mastering.md#mastering)

The last step. The mix becomes one song, and you give it its final tone, width and loudness. Click the project's name and choose **Switch to Mastering**. So far the Mastering view exists only in the Chrome version.

![The Mastering view: the song and its stems, the chain, the Maximizer and the meters](images/mastering.png)

## From mix to master

1. **Bounce.** The DAW plays the mix into one file, or into up to six stems that you can still balance.
2. **Set the goal** in the meters.
3. **Load a chain preset**, or add effects one by one. All [18 effects](effects/README.md) work here.
4. **Press Set to goal** in the [Maximizer](effects/maximizer.md). It measures the whole song and sets the loudness.
5. **Compare.** Before and After play equally loud, because louder almost always seems better. A reference song can join them.
6. **Export** as WAV or MP3.

If the mix changes later, the view says what changed and makes only those stems again. Versions A, B and C hold three masters of one song.

## The goals

| Goal | LUFS | For |
| --- | --- | --- |
| Open | −16 | Acoustic, classical, jazz and film music |
| Streaming | −14 | The usual choice for a release |
| Loud | −9 | CDs, downloads and DJ sets. Streaming services turn it down |

## The eleven ready-made chains

Each is made for a mix at −18 LUFS and is fitted to yours when you load it: a [Gain Stage](effects/gain-stage.md) goes in front if your mix is louder or quieter, and the Maximizer is set by measuring the whole song. "Your goal" means the one set in the meters. If you are not sure, start with Streaming all-round.

![The window with the chain presets](images/chain-presets.png)

<!-- chains -->

| Chain | Loudness, LUFS | What it is for | Effects, in order |
| --- | --- | --- | --- |
| Clean and natural | Your goal | Small moves that nobody notices, and a careful limiter. A good place to start with a mix that is already right. | EQ, Compressor, Maximizer |
| Streaming all-round | Streaming −14 | The common chain, in the usual order: balance, glue, warmth, width, loudness. Fits most songs that go to streaming services. | EQ, Compressor, Saturation, Width, Maximizer |
| Warm and analog | Your goal | Round and thick, like a desk with tubes and tape. For mixes that sound thin, cold or too digital. | EQ, Compressor, Saturation, Width, Maximizer |
| Loud and punchy | Loud −9 | Dense and up front, while drums still hit. For CDs, downloads and DJ sets. Streaming services turn it down. | EQ, Multiband, Compressor, Saturation, Width, Maximizer |
| Hip-hop and electronic, big lows | Loud −9 | Heavy, steady lows in the middle, and wide above. For music that lives on kick and bass. | EQ, Multiband, Saturation, Width, Maximizer |
| Pop, bright and wide | Streaming −14 | Shine and space, with highs that never sting. For pop, synths and layered voices. | EQ, Multiband, Compressor, Width, Maximizer |
| Rock and band | Your goal | Firm drums and guitars that push together. For bands recorded in a room, and anything with loud guitars. | EQ, Compressor, Saturation, Width, Maximizer |
| Acoustic and open | Open −16 | Keeps quiet parts quiet and loud parts loud. For acoustic, classical, jazz and film music. | EQ, Compressor, Maximizer |
| Voice in front | Your goal | Brings the middle forward, where the voice is, and softens harsh consonants. For singer-songwriters, and mixes with the voice too low. | EQ, Multiband, Compressor, Width, Maximizer |
| Ready for vinyl | None added | What a cutting engineer likes to get: lows in mono, calm highs, and no loudness squeezed in. | EQ, Multiband, Width, Maximizer |
| Only make it loud | Your goal | Just the Maximizer, set to the goal. For a mix that needs nothing else. | Maximizer |

<!-- /chains -->

**Save…** keeps a chain of your own for other songs. It stays in the browser, and can be saved as a file for another one. Effects on single stems and automation are not part of a chain.
