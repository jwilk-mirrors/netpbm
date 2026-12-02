/*
 * pbmtoibm23xx -- print pbm file on IBM 23XX printers
 * Copyright (C) 2004  Jorrit Fahlke <jorrit@jorrit.de>
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License version
 * 2 or later as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307
 * USA
 */

/*
 * This program is primarily based on the description of Brothers PPDS
 * emulation (see
 * http://www.brother.de/download/send_file.cfm?file_name=guide_ibmpro.pdf).
 * However, there are some differences.  Their document states that
 * ESC J does linefeed in terms of 1/216" -- my printer clearly does
 * it in terms of 1/240".  Also, the quick and the slow mode for
 * double density printing really makes a difference on my printer,
 * the result of printing tiger.ps in quick double density mode was
 * worse than printing it in single density mode.
 *
 * If anyone Knows of any better documentation of the language used by
 * the IBM 23XX or PPDS in general, please send a mail to
 * Jö Fahlke <jorrit@jorrit.de>.
 *
 * All the graphics modes of the printer differ only in the resolution
 * in x they provide (and how quick they do their job).  They print a
 * line of 8 pixels height and variable widths.  The bitlines within
 * the line are 1/60" apart, so that is the resolution you can
 * normally achieve in y.  But the printer is able to do line feeds in
 * terms of 1/240", so the trick to print in higher resolutions is to
 * print in several interleaved passes, and do a line feed of 1/240"
 * or 1/120" in between.
 */

#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pm_c_util.h"
#include "mallocvar.h"
#include "shhopt.h"
#include "pbm.h"

struct CmdlineInfo {
    unsigned char graphMode;
    unsigned int  passCt;
    unsigned int  fileCt;
    const char ** inputFile;
};



static void
parseCommandLine(int argc, const char ** const argv,
                 struct CmdlineInfo * const cmdlineP) {

    optStruct3 opt;
    optEntry option_def[100];

    unsigned int option_def_index = 0;
    unsigned int xresSpec, yresSpec;
    unsigned int xres, yres;
    unsigned int slowMode;

    OPTENT3(0, "xres", OPT_UINT, &xres, &xresSpec, 0);
    OPTENT3(0, "yres", OPT_UINT, &yres, &yresSpec, 0);
    OPTENT3(0, "slow", OPT_FLAG, NULL,  &slowMode, 0);

    opt.opt_table = option_def;
    opt.short_allowed = 0;
    opt.allowNegNum = 0;

    pm_optParseOptions4(&argc, argv, opt, sizeof(opt), 0);
        /* Uses and sets argc, argv, and some of *cmdlineP and others. */

    if (!xresSpec)
        pm_error("You must specify the -xres option");
    if (!yresSpec)
        pm_error("You must specify the -yres option");

    switch (xres) {
    case  60: cmdlineP->graphMode = 'K';                  break;
    case 120: cmdlineP->graphMode = slowMode ? 'L' : 'Y'; break;
    case 240: cmdlineP->graphMode = 'Z';                  break;
    default:
        pm_error("-xres must be 60, 120, or 240.  You specified %u", xres);
    }

    if (yres != 60 && yres != 120 && yres != 240)
        pm_error("-yres must be 60, 120, or 240.  You specified %u", yres);

    cmdlineP->passCt = yres / 60;

    cmdlineP->fileCt = MAX(argc-1, 1);

    MALLOCARRAY_NOFAIL(cmdlineP->inputFile, cmdlineP->fileCt);

    if (argc-1 < 1)
        cmdlineP->inputFile[0] = "-";
    else {
        unsigned int i;
        for (i = 0; i < argc-1; ++i)
            cmdlineP->inputFile[i] = argv[i+1];
    }
}



static void
readPrinterRaster(FILE *          const ifP,
                  unsigned int    const cols,
                  unsigned int    const rows,
                  int             const format,
                  unsigned int    const passCt,
                  unsigned int    const row,
                  bit *           const bitrow,
                  unsigned char * const output) {

    unsigned int bitline;
        /* pixel line within a single printing line */

    memset(output, 0, sizeof(*output) * cols * passCt);
        /* Initialize buffer to all white */

    assert(passCt <= 4); /* 240 max dpi, 60 dpi per pass */

    for (bitline = 0; bitline < 8; ++bitline) {
        unsigned int pass;

        for (pass = 0; pass < passCt; ++pass) {
            /* don't read beyond the end of the image if height is not a
               multiple of passes
            */
            if (row + bitline * passCt + pass < rows) {
                unsigned int col;

                pbm_readpbmrow(ifP, bitrow, cols, format);

                for (col = 0; col < cols; ++col) {
                    if (bitrow[col] == PBM_BLACK) {
                        output[cols * pass + col] |=
                            1 << (7 - bitline);
                    }
                }
            }
        }
    }
}



static void
printLine(const unsigned char * const output,
          unsigned char         const graphMode,
          unsigned int          const passCt,
          unsigned int          const cols) {

    unsigned int pass;

    for (pass = 0; pass < passCt; ++pass) {
        /* write graphics data */
        putchar(0x1b); putchar(graphMode);
        putchar(cols & 0xff); putchar((cols >> 8) & 0xff);
        fwrite(output + pass * cols, sizeof(*output), cols, stdout);

        /* Carriage return */
        putchar('\r');

        /* move one pixel down */
        putchar(0x1b); putchar('J'); putchar(4 / passCt);
    }
}



static void
doOneStream(FILE *        const ifP,
            unsigned char const graphMode,
            unsigned int  const passCt) {
/*----------------------------------------------------------------------------
   Read all PBM images from *ifP and print them.
-----------------------------------------------------------------------------*/
    int eof;

    while (pbm_nextimage(ifP, &eof), eof == 0) {
        int cols, rows, format;
        unsigned int row;
        unsigned char * output;
            /* Buffer for one row of the to-be-printed data */
        bit * bitrow;
            /* Input buffer */

        pbm_readpbminit(ifP, &cols, &rows, &format);

        if (cols > UINT_MAX/passCt)
            pm_message("Image too wide for computations (%u columns)", cols);

        MALLOCARRAY(output, cols * passCt);
        if (output == NULL) {
            pm_error("Unable to allocate a buffer for %u columns, "
                     "%u passes", cols, passCt);
        }

        bitrow = pbm_allocrow(cols);

        for (row = 0; row < rows; row += 8 * passCt) {
            readPrinterRaster(ifP, cols, rows, format, passCt, row,
                              bitrow, output);

            printLine(output, graphMode, passCt, cols);

            /* move one line - passes pixel down */
            putchar(0x1b); putchar('J'); putchar(24 - 4);
        }
        putchar(0x0c); /* Form-feed */

        pbm_freerow(bitrow);
        free(output);
    }
}



int
main(int argc, const char ** argv) {

  struct CmdlineInfo cmdline;
  unsigned int i;

  pm_proginit(&argc, argv);

  parseCommandLine(argc, argv, &cmdline);

  putchar(0x11);    /* Enable printer in case it is disabled */

  for (i = 0; i < cmdline.fileCt; ++i) {
      FILE * ifP;

      pm_message("opening '%s'", cmdline.inputFile[i]);

      ifP = pm_openr(cmdline.inputFile[i]);

      doOneStream(ifP, cmdline.graphMode, cmdline.passCt);

      pm_close(ifP);
  }

  free(cmdline.inputFile);

  return 0;
}



