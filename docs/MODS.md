# Mods

A mod is a folder of pictures the games show in place of their own textures. The disc is never changed and nothing of a
mod runs as a program.

```
mods\                          beside athena-r.ini; the launcher's Mods page opens it
  Red blades\
    63a9bc73b51c3944.png       in place of the texture with this id
    gow1\  gow2\               the same, for one of the games only
  HD textures\
    ...
```

- **Names.** The first sixteen characters are the texture's id; after an underscore anything may follow
  (`63a9bc73b51c3944_hatch.png`). Folders inside a mod are as you like, but `gow1` and `gow2` are read by God of War and
  God of War II alone.
- **PNG** of any size, or **DDS**: BC1 (DXT1), BC2, BC3 (DXT5) or BC7, sides a multiple of 4, with all its levels. A PNG takes
  four to eight times the video memory of a DDS and is decoded first; for more than a few pictures, DDS.
- **Two mods with the same texture:** the one with fewer pictures wins. A mod for one thing goes over an HD pack by itself.
- **On and off.** The launcher's Mods page has a switch for each mod, for the next start of a game, and one for all of them,
  which F1, Graphics, Texture mods also has in the game.
- The log of a session (`logs`) has a `[mods]` line for each mod, and one for each picture that could not be read. The
  game's own texture stays then. It is also what is drawn until a picture is read, a moment after it is first needed.

## The games' textures as pictures

```
pip install pillow numpy xxhash
python scripts/textures.py extract textures
```

writes all 5,120 textures of both games as `<id>_<width>x<height>.png` in less than a minute: `gow1`, `gow2`, and beside those
folders the ones both games have. A picture for one has to be the same way round as it is there. Change one, put it in a folder
in `mods`, done. The disc has to be mounted, which the launcher does.

To find one: start with the environment variable `ATHENA_TEXTURE_LOG=1`, and the log has a line with the id of each texture as it
is first drawn.

Not among them: the disc's menu, movies, one picture of the whole screen. Letters and buttons are not textures in these games but shapes.

## Larger originals

```
python scripts/textures.py originals
```

The disc has some 550 textures twice: God of War II has many of God of War's at half their size, and Kratos in his armour twice
as large on its title screen. This makes `mods\Larger originals` in half a minute, which shows the larger one for the smaller, in
the smaller one's colours. Nothing is made up and no upscaler is needed.

## An HD pack from your disc

```
python scripts/textures.py upscaler
python scripts/textures.py hd
```

The first fetches [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN) (BSD-3-Clause) and the model 4x-UltraSharp by Kim2091
(CC BY-NC-SA 4.0, from [Upscayl](https://github.com/upscayl/upscayl)) into `upscaler`. The second makes `mods\HD textures`
with them: each texture twice as wide and high, as DDS. By a sample of 120 that is about an hour on a Radeon RX 6700 XT, and
1 GB. Stopped, it goes on where it was; `--limit 40` makes a few to look at first. `--upscaler` and `--model` take another model
for the same program.

The textures the disc has larger itself are taken from there.

```
python scripts/textures.py kratos
```

makes `mods\Kratos and blades` with the same upscaler in less than a minute: the blades of both games four times as large, with the
grain and scratches of metal, and Kratos twice as large, with the skin of God of War II's title screen. It has fewer pictures
than the others, so it goes over them. His other costumes and the other weapons are not in it.

What it gives depends on the internal resolution (Graphics). At 720p the extra texels are drawn on what is near alone.

These mods are made from the game: they are yours, not to be passed on, and this project gives none out.

How it does it: some of these textures are stored bigger than their detail. An upscaler takes such a picture for one that is
meant to be soft and gives it back soft. From half its size it comes back sharp, but a pattern, an ornament or hair comes back as
another one. So most are made both ways, and put together by place: where making the picture smaller loses nothing, a wall or a
floor, the one from half its size; where it does, the other. Then the colours are set back to the game's, a texture that repeats
still meets at its edges, and transparency is made bigger by itself.
