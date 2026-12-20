/*
 *
 * (c) Robert Tinsley, 2003 (http://www.thepoacher.net/contact)
 *
 * Released under the GPL (http://www.fsf.org/licenses/gpl.txt)
 *
 *
 * CHANGES
 *
 * v1.00 2003-02-28 Original version
 *
 * v1.10 2003-03-02
 *  + changed to use pam_* routines rather than ppm_*
 *  + changed to use pm_* rather than fopen()/fclose()
 *  + renamed from ppmgrid to pampup9
 *  + wrote a man-page (actually, html)
 *
 * Changes by Bryan Henderson for inclusion in the Netpbm package (fully
 * exploiting Netpbm library).  Renamed to Pampop9.  March 2003.
 *
 */

#include <stdio.h>
#include <stdlib.h> /* atoi() */

#include "nstring.h"
#include "pam.h"



int
main(int argc, const char ** argv) {

    const char * filename;
    int xtiles, ytiles, xdelta, ydelta;
    FILE *ifP;

    struct pam spam, dpam;
    tuple **spix, *dpix;
    int xtilesize, ytilesize, dx, dy;

    pm_proginit(&argc, argv);

    if (argc-1 != 5) {
        pm_error("Wrong number of arguments.  Program requires 5 arguments:  "
                 "input file name, horizontal tile count, "
                 "vertical tile count, horizontal delta, and vertical delta.  "
                 "You supplied %u", argc-1);
    }

    filename = argv[1];
    xtiles   = atoi(argv[2]);
    ytiles   = atoi(argv[3]);
    xdelta   = atoi(argv[4]);
    ydelta   = atoi(argv[5]);

    if (streq(filename, ""))
        pm_error("Filename argument is null string");

    if (xtiles <= 0 || ytiles <= 0)
        pm_error("tile count arguments must be positive");
    if (xdelta < 0 || ydelta < 0)
        pm_error("tile delta arguments cannot be negative");

    /* read src pam */

    ifP = pm_openr(filename);

    spix = pnm_readpam(ifP, &spam, PAM_STRUCT_SIZE(tuple_type));

    /* init dst pam */

    xtilesize = spam.width  - (xtiles - 1) * xdelta;
    ytilesize = spam.height - (ytiles - 1) * ydelta;

    if (xtilesize <= 0)
        pm_error("xtilesize must be positive.  You specified %d", xtilesize);

    if (ytilesize <= 0)
        pm_error("ytilesize must be positive.  You specified %d", ytilesize);

    dpam = spam;
    dpam.file   = stdout;
    dpam.width  = xtiles * xtilesize;
    dpam.height = ytiles * ytilesize;

    dpix = pnm_allocpamrow(&dpam);

    pnm_writepaminit(&dpam);

    /* generate dst pam */

    for (dy = 0; dy < dpam.height; dy++) {
        int const sy = ((int) (dy / ytilesize)) * ydelta + (dy % ytilesize);

        for (dx = 0; dx < dpam.width; dx++) {
            int const sx =
                ((int) (dx / xtilesize)) * xdelta + (dx % xtilesize);

            unsigned int p;

            for (p = 0; p < spam.depth; ++p) {
                dpix[dx][p] = spix[sy][sx][p];
            }
        }
        pnm_writepamrow(&dpam, dpix);
    }

    pm_close(ifP);

    pnm_freepamarray(spix, &spam);
    pnm_freepamrow(dpix);
}
