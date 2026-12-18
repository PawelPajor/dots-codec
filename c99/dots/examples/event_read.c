/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 *
 * Reads a stream and prints each frame: one line per row, each block
 * in Braille.
 *
 * Usage: event_read <file.dots>
 */

#define DOTS_IMPLEMENTATION
#include <dots.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The state of the grid, and what is printed of it. */
struct player {
  struct dots_composer composer;
  unsigned char *blocks; /* free them with free */
  size_t columns;
  size_t rows;
  bool first; /* no frame printed yet */
};

/* Prints a block as its Braille pattern, in UTF-8: always 3 octets. */
static void print_block(unsigned char block) {
  uint32_t point = dots_braille(block);

  putchar((int)(0xE0 | (point >> 12)));
  putchar((int)(0x80 | ((point >> 6) & 0x3F)));
  putchar((int)(0x80 | (point & 0x3F)));
}

/*
 * Starts the grid of a stream: one cell per column and row. Returns
 * false, and says so, if calloc fails.
 */
static bool player_start(struct player *player,
                         const struct dots_header *header) {
  size_t count;

  player->first = true;
  player->columns = (size_t)header->dimensions.x;
  player->rows = (size_t)header->dimensions.y;
  count = player->columns * player->rows;
  player->blocks = (unsigned char *)calloc(count, 1);
  if (player->blocks == NULL) {
    fputs("out of memory\n", stderr);
    return false;
  }
  dots_composer_init(&player->composer, header, player->blocks, count);
  return true;
}

/*
 * Prints the blocks, one line per row, in Braille. A blank line between
 * frames.
 */
static void player_print(struct player *player) {
  size_t y;

  if (!player->first) {
    putchar('\n');
  }
  player->first = false;
  for (y = 0; y < player->rows; ++y) {
    size_t x;

    for (x = 0; x < player->columns; ++x) {
      print_block(player->blocks[y * player->columns + x]);
    }
    putchar('\n');
  }
}

/* What the program does after an event. */
enum next { NEXT_MORE, NEXT_DONE, NEXT_FAIL };

/* Handles an event of the reader. */
static enum next handle(struct player *player, const struct dots_event *event) {
  switch (event->type) {
  case DOTS_EVENT_NONE:
    return NEXT_MORE;
  case DOTS_EVENT_HEADER:
    return player_start(player, &event->header) ? NEXT_MORE : NEXT_FAIL;
  case DOTS_EVENT_END_OF_STREAM:
    return NEXT_DONE;
  case DOTS_EVENT_ERROR:
    fprintf(stderr, "ill-formed: %s at offset %llu\n",
            dots_code_name(event->code), (unsigned long long)event->offset);
    return NEXT_FAIL;
  default:
    dots_composer_apply(&player->composer, event);
    if (event->type == DOTS_EVENT_END_OF_BLOCKS) {
      player_print(player);
    }
    return NEXT_MORE;
  }
}

int main(int argc, char **argv) {
  unsigned char buffer[4096];
  struct dots_reader reader;
  struct dots_event event;
  struct player player;
  enum next next = NEXT_MORE;
  FILE *file;

  if (argc != 2) {
    fputs("usage: event_read <file.dots>\n", stderr);
    return EXIT_FAILURE;
  }
  file = fopen(argv[1], "rb");
  if (file == NULL) {
    perror(argv[1]);
    return EXIT_FAILURE;
  }
  memset(&player, 0, sizeof player); /* no blocks before the header */
  dots_reader_init(&reader);

  /* Feed the file in buffers, an event per call, up to its end. */
  while (next == NEXT_MORE) {
    size_t size = fread(buffer, 1, sizeof buffer, file);
    const unsigned char *data = buffer;

    if (size == 0) {
      if (ferror(file)) {
        fputs("cannot read the file\n", stderr);
        next = NEXT_FAIL;
        break;
      }
      dots_reader_finish(&reader, &event);
      next = handle(&player, &event);
      break;
    }
    while (size > 0 && next == NEXT_MORE) {
      size_t used = dots_reader_feed(&reader, data, size, &event);

      data += used;
      size -= used;
      next = handle(&player, &event);
    }
  }

  free(player.blocks);
  fclose(file);
  return next == NEXT_DONE ? EXIT_SUCCESS : EXIT_FAILURE;
}
