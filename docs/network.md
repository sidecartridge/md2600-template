# From the network to the TV

A file from a web server into your app's memory, over http or https, with one call, while the console keeps running. What you do with it is
yours: text for the screen, a picture, a level, a table of scores.

- **Use it** for what changes after the app is out: news, the level of the day.
- **Do not** put in the image's place what the game cannot do without: with no network the app has to play all the same.

## The demos

Both ask for a file of `examples/network` in this repository, over https, and are in `rp/src/netdemo.c`. In
[the menu](menu.md):

- **"A text from the network"**, demo 21, on [the banked text](text.md): how it goes on the first line, then the file. Fire asks again.
- **"A picture from the network"**, demo 22, on [the bitmap](bitmap.md): a bar grows with the file, and then the picture. The bar turns red
  when it does not come.

A file that failed is asked for again ten seconds later.

## The interface

`rp/src/include/fetch.h`, from your entry's `.poll`, on core 0, with [the radio](radio.md) joined:

```c
static uint8_t level[2048];
static bool asked, going;

if (wifi_poll() == WIFI_JOINED && !asked) {
  asked = going = fetch_start("https://example.com/level1", level, sizeof(level));
}
if (going && fetch_poll() != FETCH_GOING) {
  going = false;
  if (vcsromFetch.state == FETCH_DONE) use(level, vcsromFetch.bytes);
}
```

- **One file at a time**: `fetch_start()` is false while another one goes on. The buffer is the fetch's until it ends.
- **How it ended stays** until the next `fetch_start()`: use the file once, as above.
- `fetch_poll()` says how it goes, and `fetch_says()` puts it in words for the TV. `vcsromFetch` has the bytes so far, the
  total when the server says it, and the server's own status.

| It ended as | Because |
| --- | --- |
| `FETCH_DONE` | The file is in the buffer, whole if `vcsromFetch.total` is not 0 |
| `FETCH_BAD_URL` | It is not `http://` nor `https://`, or is too long |
| `FETCH_NO_HOST` | Nobody has that name, or nobody answered for the names |
| `FETCH_NO_ANSWER` | No server there, or none that speaks the same, or no memory left for the encryption: fifteen seconds at most |
| `FETCH_REFUSED` | The server said no: 404 and the like, in `vcsromFetch.status` |
| `FETCH_TOO_BIG` | It does not fit in the buffer |
| `FETCH_CUT` | It ended before its end, or nothing came for fifteen seconds |
| `FETCH_FAILED` | No memory, more than five redirects, or a file sent in chunks, which it does not put together |

Redirects are followed, from http to https too. A file of a GitHub release takes two.

## What https is here

**Encryption, and nothing else.** Nobody reads the file on its way, but the server's certificate is not checked: the board has no list of
authorities, and no date. Whoever controls the network can answer in the server's place. So never send a password or a key, never run
what comes, and check every length and number in the file before you use it, as with a file that a stranger made.

It speaks TLS 1.2 (`rp/src/mbedtls_config.h`): a server that takes only 1.3 is `FETCH_NO_ANSWER`.

## The rules

- **Under a screen that core 1 keeps**: [the banked text](text.md), or [the bitmap](bitmap.md) already shown. The start of an encrypted
  connection is mathematics, and takes the processor: Booster's main loop has stopped for over a second in a download. SELECT waits too. With
  [the framebuffer](framebuffer.md) frames are lost: fetch between two screens, never in a game.
- **`wifi_poll()`, then `fetch_poll()`, on every turn.**
- **Give a file a version, or a length to check.** When the server does not say how long it is (`vcsromFetch.total` is 0), a
  file cut short is `FETCH_DONE` too: only your own check knows. The picture's demo shows only what has its exact size. A server's error page can come as a good
  file.
- **A new file may take minutes to arrive**: servers like GitHub's keep the old one for five.
- **A public place.** The app is published, and any key in it with it.

## A picture for it

```sh
python3 tools/dev/picture.py convert planet.png examples/network/planet.bin
```

makes `planet-pal.bin` and `planet-ntsc.bin`: the background, the pixels and the colours, as `BitmapPicture` has them, 1,921 bytes.

## On the emulator

The demos work as on the board, and really ask GitHub, once the flash image has a network ([the radio](radio.md#on-the-emulator)). The
encryption is the app's own too. With your files and your server, as the checks do:

```sh
python3 tools/dev/testserver.py --root examples/network --http-port 8000 --https-port 8443 --ecdsa-port 0 --sha384-port 0
emu/emumd2600/tools/mdfw build -f mdfw.ini -o build/emu/local.mdfw --replace rp/src/netdemo.c=$PWD/emu/local_net.c
```

and run it with `-O url=http://10.0.2.2:8000/ -O room=4096`. This computer is `10.0.2.2` there. The time that the encryption takes is only on the board.

## What it costs

- **The image**, release builds on 2026-12-30, with the two demos, against the same app before them: `.text` 124,460 to 212,684 bytes,
  `.rodata` 466,404 to 515,216, `.data` 13,848 to 13,888, `.bss` 22,256 to 22,832. lwIP's buffers are 18 KB larger, as an encrypted
  record of 16 KB has to fit whole. An app that never calls `fetch.h` has none of the code.
- **The heap**: 21 KB for an encrypted connection's two buffers, and more while it starts.
- **Core 0's stack**: about 5 KB at the deepest, by the compiler's own figures (`stackdepth.py`), past the 4 KB that the SDK gives. So it is
  16 KB, at the top of the main RAM (`CMakeLists.txt`).
- **Time**, the heap and the stack are measured on the board before the release: `vcsromWifi.pollMaxUs`, and `swd.py heap` and `stack`.

## How it is checked

1. **On the host**: the address and the server's first words, `tests/host/test_urlparse.c` and `test_httphdr.c`, taken from Booster with the code.
2. **On the emulator**, in `make emu-check`, with a server of its own (`tests/emu/netserver.py`, on `tools/dev/testserver.py`): the text over
   http and over https with three kinds of certificate, on PAL and NTSC; the picture, pixel by pixel; its bar, white and red; every redirect; and each
   way to fail in the table but the lack of memory, with what the player reads. The main loop is never away. `emu/blocking_fetch.c`, which waits
   for the file, must fail.
3. **On the board**, before the release: a real network and GitHub, the times, the heap and the stack.
