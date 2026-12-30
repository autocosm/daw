# Mastering

[Documentation](README.md) · [User guide](daw-user-guide.pdf), page 22 · [Developer notes](development/export-and-mastering.md#mastering)

The last step. The mix becomes one song, and you give it its final tone, width and loudness. Click the project's name and choose **Switch to Mastering**. So far the Mastering view exists only in the Chrome version.

![The Mastering view: the song and its stems, the chain, the Maximizer and the meters](images/mastering.png)

## From mix to master

1. **Bounce.** The DAW plays the mix into one file, or into up to six stems that you can still balance.
2. **Set the goal** in the meters.
3. **Load a chain preset**, or add effects one by one. All [20 effects](effects/README.md) work here.
4. **Press Set to goal** in the [Maximizer](effects/maximizer.md). It measures the whole song and sets the loudness.
5. **Compare.** Before and After play equally loud, because louder almost always seems better. A reference song can join them.
6. **Export** as WAV or MP3.

If the mix changes later, the view says what changed and makes only those stems again. Versions A, B and C hold three masters of one song.

## The goals

Click the goal in the meters and drag the slider, in steps of 0.1 LUFS. It shows what each range is good for. It ends at −12 until you click its **…** button, which adds the two loudest ranges. The Export window of the mix has the same slider under **Set the loudness**.

![The loudness slider](images/loudness.png)

| LUFS | Name | For |
| --- | --- | --- |
| −18 to −17 | Natural | Classical, film music and solo instruments. Can sound quieter than other songs on streaming services |
| −17 to −15 | Open | Acoustic music, folk and jazz. Apple Music plays at −16 |
| −15 to −13 | Streaming | The usual choice for a release. Spotify, YouTube and Tidal play at −14 |
| −13 to −11 | Full | Pop, rock and hip-hop. Streaming services turn it down a little |
| −11 to −9 | Loud | DJ sets, CDs and downloads. Streaming services turn it down |
| −9 to −8 | Smashed | Chaos on purpose. The limiter may take off up to 24 dB here, and 12 dB everywhere else |

## The eleven ready-made chains

Each is made for a mix at −18 LUFS and is fitted to yours when you load it: a [Gain Stage](effects/gain-stage.md) goes in front if your mix is louder or quieter, and the Maximizer is set by measuring the whole song. "Your goal" means the one set in the meters. If you are not sure, start with Streaming all-round.

![The window with the chain presets](images/chain-presets.png)

<!-- chains -->

| Chain | Loudness, LUFS | What it is for | Effects, in order |
| --- | --- | --- | --- |
| Clean and natural | Your goal | Small moves that nobody notices, and a careful limiter. A good place to start with a mix that is already right. | EQ, Compressor, Maximizer |
| Streaming all-round | Streaming −14 | The common chain, in the usual order: balance, glue, warmth, width, loudness. Fits most songs that go to streaming services. | EQ, Compressor, Saturation, Width, Maximizer |
| Warm and analog | Your goal | Round and thick, like a desk with tubes and tape. For mixes that sound thin, cold or too digital. | EQ, Compressor, Saturation, Width, Maximizer |
| Loud and punchy | Loud −10 | Dense and up front, while drums still hit. For CDs, downloads and DJ sets. Streaming services turn it down. | EQ, Multiband, Compressor, Saturation, Width, Maximizer |
| Hip-hop and electronic, big lows | Loud −10 | Heavy, steady lows in the middle, and wide above. For music that lives on kick and bass. | EQ, Multiband, Saturation, Width, Maximizer |
| Pop, bright and wide | Streaming −14 | Shine and space, with highs that never sting. For pop, synths and layered voices. | EQ, Multiband, Compressor, Width, Maximizer |
| Rock and band | Your goal | Firm drums and guitars that push together. For bands recorded in a room, and anything with loud guitars. | EQ, Compressor, Saturation, Width, Maximizer |
| Acoustic and open | Open −16 | Keeps quiet parts quiet and loud parts loud. For acoustic, classical, jazz and film music. | EQ, Compressor, Maximizer |
| Voice in front | Your goal | Brings the middle forward, where the voice is, and softens harsh consonants. For singer-songwriters, and mixes with the voice too low. | EQ, Multiband, Compressor, Width, Maximizer |
| Ready for vinyl | None added | What a cutting engineer likes to get: lows in mono, calm highs, and no loudness squeezed in. | EQ, Multiband, Width, Maximizer |
| Only make it loud | Your goal | Just the Maximizer, set to the goal. For a mix that needs nothing else. | Maximizer |

<!-- /chains -->

**Save…** keeps a chain of your own for other songs. It stays in the browser, and can be saved as a file for another one. Effects on single stems and automation are not part of a chain.
