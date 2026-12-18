/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 *
 * Reads a stream and prints each frame: one line per row, a cell's
 * character, else its block in Braille.
 *
 * Usage: event_read <file.dtan>
 */

#define DTAN_IMPLEMENTATION
#include <dtan.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The state of the grid, and what is printed of it. */
struct player {
  struct dtan_evt_composer composer;
  struct dtan_cell *cells; /* free them with free */
  size_t columns;
  size_t rows;
  bool first; /* no frame printed yet */
};

/* Prints a code point in UTF-8. */
static void print_utf8(uint32_t point) {
  if (point < 0x80) {
    putchar((int)point);
  } else if (point < 0x800) {
    putchar((int)(0xC0 | (point >> 6)));
    putchar((int)(0x80 | (point & 0x3F)));
  } else if (point < 0x10000) {
    putchar((int)(0xE0 | (point >> 12)));
    putchar((int)(0x80 | ((point >> 6) & 0x3F)));
    putchar((int)(0x80 | (point & 0x3F)));
  } else {
    putchar((int)(0xF0 | (point >> 18)));
    putchar((int)(0x80 | ((point >> 12) & 0x3F)));
    putchar((int)(0x80 | ((point >> 6) & 0x3F)));
    putchar((int)(0x80 | (point & 0x3F)));
  }
}

/*
 * Starts the grid of a stream: one cell per column and row. Returns
 * false, and says so, if calloc fails.
 */
static bool player_start(struct player *player,
                         const struct dtan_header *header) {
  size_t count;

  player->first = true;
  player->columns = (size_t)header->dimensions.x;
  player->rows = (size_t)header->dimensions.y;
  count = player->columns * player->rows;
  player->cells = (struct dtan_cell *)calloc(count, sizeof *player->cells);
  if (player->cells == NULL) {
    fputs("out of memory\n", stderr);
    return false;
  }
  dtan_evt_composer_init(&player->composer, header, player->cells, count);
  return true;
}

/*
 * Prints the cells, one line per row: a cell's character, else its
 * block in Braille. A blank line between frames.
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
      const struct dtan_cell *cell = &player->cells[y * player->columns + x];

      print_utf8(cell->character != 0 ? cell->character
                                      : dtan_braille(cell->block));
    }
    putchar('\n');
  }
}

/* What the program does after an event. */
enum next { NEXT_MORE, NEXT_DONE, NEXT_FAIL };

/* Handles an event of the reader. */
static enum next handle(struct player *player,
                        const struct dtan_evt_event *event) {
  switch (event->type) {
  case DTAN_EVT_EVENT_NONE:
    return NEXT_MORE;
  case DTAN_EVT_EVENT_HEADER:
    return player_start(player, &event->header) ? NEXT_MORE : NEXT_FAIL;
  case DTAN_EVT_EVENT_END_OF_STREAM:
    return NEXT_DONE;
  case DTAN_EVT_EVENT_ERROR:
    fprintf(stderr, "ill-formed: %s at offset %llu\n",
            dtan_code_name(event->code), (unsigned long long)event->offset);
    return NEXT_FAIL;
  default:
    dtan_evt_composer_apply(&player->composer, event);
    if (event->type == DTAN_EVT_EVENT_END_OF_TEXT) {
      player_print(player);
    }
    return NEXT_MORE;
  }
}

int main(int argc, char **argv) {
  unsigned char buffer[4096];
  struct dtan_evt_reader reader;
  struct dtan_evt_event event;
  struct player player;
  enum next next = NEXT_MORE;
  FILE *file;

  if (argc != 2) {
    fputs("usage: event_read <file.dtan>\n", stderr);
    return EXIT_FAILURE;
  }
  file = fopen(argv[1], "rb");
  if (file == NULL) {
    perror(argv[1]);
    return EXIT_FAILURE;
  }
  memset(&player, 0, sizeof player); /* no cells before the header */
  dtan_evt_reader_init(&reader);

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
      dtan_evt_reader_finish(&reader, &event);
      next = handle(&player, &event);
      break;
    }
    while (size > 0 && next == NEXT_MORE) {
      size_t used = dtan_evt_reader_feed(&reader, data, size, &event);

      data += used;
      size -= used;
      next = handle(&player, &event);
    }
  }

  free(player.cells);
  fclose(file);
  return next == NEXT_DONE ? EXIT_SUCCESS : EXIT_FAILURE;
}
