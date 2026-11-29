/*
 * This software is copyrighted as noted below.  It may be freely copied,
 * modified, and redistributed, provided that the copyright notice is
 * preserved on all copies.
 *
 * There is no warranty or other guarantee of fitness for this software,
 * it is provided solely "as is".  Bug reports or fixes may be sent
 * to the author, who may or may not act on them as he desires.
 *
 * You may not include this software in a program or other software product
 * without supplying the source, or without informing the end-user that the
 * source is available for no extra charge.
 *
 * If you modify this software, you should include a notice giving the
 * name of the person performing the modification, the date of modification,
 * and the reason for such modification.
 *
 *  Modified at BRL 16-May-88 by Mike Muuss to avoid Alliant STDC desire
 *  to have all "void" functions so declared.
 */
/*
 * rle_putrow.c - Save a row of the fb to a file.
 *
 * Author:      Spencer W. Thomas
 *              Computer Science Dept.
 *              University of Utah
 * Date:        1 April 1981
 * Copyright (c) 1981,1986 Spencer W. Thomas
 *
 * $Id: rle_putrow.c,v 3.0.1.2 1992/01/28 18:29:22 spencer Exp $
 */

#include <stdio.h>

#include <pm.h>

#include "rle_put.h"
#include "rle.h"


#define FALSE   0
#define TRUE    1


static int
findruns(rle_pixel * const row,
         int         const rowlen,
         int         const color,
         int         const nrunAlready,
         short    (* const brun)[2]) {
/*----------------------------------------------------------------------------
  Find runs not a given color in the row.

  Inputs:
       row:            Row of pixel values
       rowlen:         Number of pixels in the row.
       color:          Color to compare against.
       nrun:           Number of runs already found (in different colors).
       brun:           Runs found in other color channels already.
  Outputs:
       brun:           Modified to reflect merging of runs in this color.
       Returns number of runs in brun.
-----------------------------------------------------------------------------*/

    /* Algorithm:

       Search for occurrences of pixels not of the given color outside the
       runs already found.  When some are found, add a new run or extend an
       existing one.  Adjacent runs with fewer than two pixels intervening are
       merged.
    */
    int i;
    int nrun;

    for (i = 0, nrun = nrunAlready; i <= nrun; ) {
        int lower, upper;
        int s;
        /* Assert: 0 <= i <= rowlen
           brun[i] is the run following the "blank" space being
           searched.  If i == rowlen, search after brun[i-1].
        */

        /* get lower and upper bounds of search */

        if (i == 0)
            lower = 0;
        else
            lower = brun[i-1][1] + 1;

        if (i == nrun)
            upper = rowlen - 1;
        else
            upper = brun[i][0] - 1;

        /* Search for beginning of run != color */

        for (s = lower; s <= upper && row[s] == color; ++s);

        if (s <= upper) {
            /* found a new run */
            if (s > lower + 1 || i == 0) {
                int j;
                /* disjoint from preceding run */
                /* Shift following runs up */
                for (j = nrun; j > i; --j) {
                    brun[j][0] = brun[j-1][0];
                    brun[j][1] = brun[j-1][1];
                }
                brun[i][0] = s;
                ++nrun;
            } else
                --i;            /* just add to preceding run */

            for ( ; s <= upper && row[s] != color; ++s);

            brun[i][1] = s - 1;

            if (s >= upper && i < nrun - 1) {
                int j;
                 /* merge with following run */
                brun[i][1] = brun[i+1][1];
                /* move following runs back down */
                for (j = i + 2; j < nrun; ++j) {
                    brun[j-1][0] = brun[j][0];
                    brun[j-1][1] = brun[j][1];
                }
                --nrun;
            }
        }

        /* Search in next space */
        ++i;
    }

    return nrun;
}



static void
putRowOneColor(rle_hdr *   const hdrP,
               short (*    const pbrun)[2],
               rle_pixel * const row,
               int         const rowlen,
               int         const nrun,
               short *     const rstartP,
               short *     const runvalP) {
/*----------------------------------------------------------------------------
   Write a scanline of one primary color to the output file.

   row[] is the scanline plane to write; it is 'rowlen' bytes long.

   'pbrun' is a list of possible runs in the scanline, based on runs in other
   color planes of the scanline.  There are 'nrun' runs in pbrun[].  For the
   jth run, pbrun[j][0] is the index in row[] of the first byte of the
   possible run, and pubrun[j][1] is the index of the last byte.
-----------------------------------------------------------------------------*/
    short rstart;
    short runval;
    int j;

    rstart = *rstartP;
    runval = *runvalP;

    if (hdrP->priv.put.brun[0][0] > 0)
        SkipPixels(pbrun[0][0], FALSE, FALSE);

    for (j = 0; j < nrun; ++j) {
        short const dstart0 = pbrun[j][0];
            /* Index of first byte in current data segment. */
        short const dend = pbrun[j][1];
            /* Index of last byte in current data segment. */

        short state;     /* State of run-finding state machine. */
        short dstart;
        int i;

        for (dstart = dstart0, i = dstart, state = DATA;
             i <= dend;
             ++i) {

            switch(state) {
            case DATA:
                if (i > dstart && runval == row[i]) {
                    /* 2 in a row may be a run. */
                    /* If odd data length, start with RUN1 */
                    if (((i - dstart) % 2) == 0)
                        state = RUN1;
                    else
                        state = RUN2;
                } else {
                    runval = row[i];    /* maybe a run starts here? */
                    rstart = i;
                }
                break;

            case RUN4:
                if (row[i] == runval) {
                    /* If the following data might be longer
                       than 255 pixels then look for 8 in a
                       row, otherwise, 6 in a row is
                       sufficient.  Fake this by skipping to
                       state RUN5.
                    */
                    if (dend - i > 255)
                        state  = RUN5;  /* Need some more. */
                    else
                        state = RUN7;   /* Next one makes a run. */
                } else {
                    state = DATA;       /* Nope, back to data */
                    runval = row[i];    /* but maybe a new run here? */
                    rstart = i;
                }
                break;

            case RUN1:
            case RUN2:
            case RUN3:
            case RUN5:
            case RUN6:
                if (row[i] == runval) {
                    ++state;
                } else {
                    state = DATA;       /* Nope, back to data */
                    runval = row[i];    /* but maybe a new run here? */
                    rstart = i;
                }
                break;

            case RUN7:
                if (row[i] == runval) {
                    /* enough in a row for a run */
                    state = INRUN;
                    putdata(row + dstart, rstart - dstart);
                    /* advance to last identical character */
                    for (; i + 1 <= dend && row[i + 1] == runval; ++i);
                } else {
                    state = DATA;               /* not a run, */
                    runval = row[i];    /* but maybe this starts one */
                    rstart = i;
                }
                break;

            case INRUN:
                if (row[i] != runval) {
                    /* run out */
                    state = DATA;
                    putrun(runval, i - rstart, FALSE);
                    runval = row[i];    /* who knows, might be more */
                    rstart = i;
                    dstart = i; /* starting a new 'data' run */
                }
                break;
            }
        }
        if (state == INRUN)
            putrun(runval, i - rstart, TRUE);   /* last bit */
        else
            putdata(row + dstart, i - dstart);

        if (j < nrun - 1)
            SkipPixels(pbrun[j+1][0] - dend - 1, FALSE, state == INRUN);
        else {
            if (rowlen - dend > 0)
                SkipPixels(rowlen - dend - 1, TRUE, state == INRUN);
        }
    }
    *rstartP = rstart;
    *runvalP = runval;
}



void
rle_putrow(rle_pixel ** const rows,
           int          const rowlen,
           rle_hdr *    const hdrP) {
/*----------------------------------------------------------------------------
  Write a scanline to the output file.

  Inputs:
       rows:           Array of pointers to rle_pixel arrays containing the
                       pixel information.  If NULL, we skip rowlen scanlines.

                       N.B. this is actually a pointer to the element in the
                       array that contains the first color channel, and
                       if there is an alpha channel, that is the element
                       BEFORE that.  It is designed to be accessed with a
                       negative array index to access the alpha channel!
                       We need to fix this some day.

       rowlen:         The number of pixels in the scanline, or the
                       number of scanlines to skip (see above).
  Outputs:
       Run length encoded information is written to hdrP->rle_file.
-----------------------------------------------------------------------------*/

    /* Algorithm:

       There are two parts:

               1. Find all "sufficiently long" runs of background
                  color.  These will not be saved at all.

               2. For each run of non-background, for each color
                  channel, find runs of identical pixel values
                  between "data" segments (of differing pixel
                  values).

       For part 1, "sufficiently long" is 2 pixels, if the following
       data is less than 256 pixels long, otherwise it is 4 pixels.
       This is enforced by a post-process merge.

       Part 1 finds runs of the background pixel value in each channel
       independently, and then merges the results.

       Part 2 uses a state machine.  For each run of non-background
       data, it searches for sufficiently long sequences of a single
       value (in each channel independently).  Sufficiently long is 4
       pixels if the following data is < 256 pixels, 6 pixels
       otherwise.  This is because the startup cost for the run is 2
       bytes, and the startup cost for a data segment is 2 bytes if
       it is < 256 pixels long, 4 bytes otherwise.  Thus a run
       shorter than 4 or 6 pixels (respectively) would actually make
       the output longer.  An additional pixel is required if the
       preceding data is an odd number of pixels long (because a
       filler byte will be output at the end of it.)
    */

    char bits[256];
    int nrun;

    if (!rows) {
        hdrP->priv.put.nblank += rowlen;
        return;
    }
    /* If not done already, allocate space to remember runs of
       non-background color.  A run of bg color must be at least 2
       bytes long to count, so there can be at most rowlen/3 of them.
    */
    if (!hdrP->priv.put.brun) {
        hdrP->priv.put.brun = (short (*)[2])malloc(
            (unsigned)((rowlen/3 + 1) * 2 * sizeof(short)) );
        if (!hdrP->priv.put.brun) {
            pm_error("%s: Malloc failed in rle_putrow, writing '%s'",
                     hdrP->cmd, hdrP->file_name);
        }
    }
    {
        int i;
        /* Unpack bitmask in hdrP struct */
        for (i = 0; i < hdrP->ncolors; ++i)
            bits[i] = RLE_BIT(*hdrP, i);
    }
    bits[255] = RLE_BIT(*hdrP, 255);

    /* If saving only non-background pixels, find runs of them.  Note
       that the alpha channel is considered to be background iff it is
       zero.
    */
    if (hdrP->background) {
        int i;
        /* Find runs in each color individually, merging them as we go. */
        nrun = 0;               /* start out with no runs */
        /* Alpha channel first */
        if (hdrP->alpha)
            nrun = findruns(rows[-1], rowlen, 0, nrun, hdrP->priv.put.brun);
        /* Now the color channels */
        for (i = 0; i < hdrP->ncolors; ++i) {
            if (bits[i])
                nrun = findruns(rows[i], rowlen, hdrP->bg_color[i],
                                nrun, hdrP->priv.put.brun);
        }
    } else {
        hdrP->priv.put.brun[0][0] = 0;
        hdrP->priv.put.brun[0][1] = rowlen - 1;
        nrun = 1;
    }
    /* One final pass merges runs with fewer than 4 intervening pixels
       if the second run is longer than 255 pixels.  This is because
       the startup cost for such a run is 4 bytes.
    */
    if (nrun > 1) {
        unsigned int i;
        for (i = nrun - 1; i > 0; --i) {
            short (* pbrun)[2] = hdrP->priv.put.brun;

            if (pbrun[i][1] - pbrun[i][0] > 255 &&
                pbrun[i-1][1] + 4 > pbrun[i][0]) {

                int j;

                pbrun[i-1][1] = pbrun[i][1];

                for (j = i; j < nrun - 1; ++j) {
                    pbrun[j][0] = pbrun[j+1][0];
                    pbrun[j][1] = pbrun[j+1][1];
                }
                --nrun;
            }
        }
    }

    if (nrun > 0) {
        short rstart;         /* Starting point of current run. */
        short runval;         /* Data value for current run. */
        int mask;

        if (hdrP->priv.put.nblank > 0) {
            SkipBlankLines(hdrP->priv.put.nblank);
            hdrP->priv.put.nblank = 0;
        }
        /* Do all channels */
        for (mask = (hdrP->alpha ? -1 : 0), rstart = 0, runval = 0;
             mask < (int)hdrP->ncolors;
             ++mask) {

            if (bits[mask & 0xff]) {
                SetColor(mask);

                /* N.B. 'mask' is -1 for alpha channel, and rows[mask] still
                   works (see definition of 'rows') and, so does
                   bits[mask & 0xff], as bits[255] is for the alpha channel.
                */

                putRowOneColor(hdrP, hdrP->priv.put.brun,
                               rows[mask], rowlen, nrun,
                               &rstart, &runval);

                if (mask != hdrP->ncolors - 1)
                    NewScanLine(FALSE);
            }
        }
    }
    /* Increment to next scanline */
    ++hdrP->priv.put.nblank;

    /* flush every scanline */
    fflush(hdrP->rle_file);
}



void
rle_put_init(rle_hdr * const hdrP) {
/*----------------------------------------------------------------------------
  Initialize the header structure for writing scanlines.

  Inputs:
       [None]
  Outputs:
       *hdrP:        Private portions initialized for output.
-----------------------------------------------------------------------------*/
    hdrP->dispatch = RUN_DISPATCH;

    if (hdrP->is_init != RLE_INIT_MAGIC) {
        hdrP->cmd = "Urt";
        hdrP->file_name = "some file";
    }
    hdrP->priv.put.nblank = 0;       /* Reinit static vars */
    /* Would like to be able to free previously allocated storage,
     * but can't count on a non-NULL value being a valid pointer.
     */
    hdrP->priv.put.brun = NULL;
    hdrP->priv.put.fileptr = 0;

    /* Only save alpha if alpha AND alpha channel bit are set. */
    if (hdrP->alpha)
        hdrP->alpha = (RLE_BIT( *hdrP, -1 ) != 0);
    else
        RLE_CLR_BIT(*hdrP, -1);
}



void
rle_put_setup(rle_hdr * const hdrP) {
/*----------------------------------------------------------------------------
  Initialize for writing RLE, and write header to output file.

  Inputs:
       *hdrP:        Describes output image.
  Outputs:
       *hdrP:        Initialized.
-----------------------------------------------------------------------------*/

    rle_put_init(hdrP);
    ++hdrP->img_num;         /* Count output images. */
    Setup();
}



void
rle_defaultBlockHook(rle_hdr * const hdrP) {
}



void
rle_puteof(rle_hdr * const hdrP) {
/*----------------------------------------------------------------------------
  Write an EOF code into the output file.
-----------------------------------------------------------------------------*/
    if (hdrP->dispatch == NO_DISPATCH) {
        /* puteof already done */
    } else {
        PutEof();
        fflush( hdrP->rle_file);
        /* Free storage allocated by rle_put_init. */
        if (hdrP->priv.put.brun) {
            free(hdrP->priv.put.brun);
            hdrP->priv.put.brun = NULL;
        }
        /* Signal that puteof has been called. */
        hdrP->dispatch = NO_DISPATCH;
    }
}



