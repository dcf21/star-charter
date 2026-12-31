// image_in.c
//
// -------------------------------------------------
// Copyright 2015-2027 Dominic Ford
//
// This file is part of StarCharter.
//
// StarCharter is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// StarCharter is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with StarCharter.  If not, see <https://www.gnu.org/licenses/>.
// -------------------------------------------------

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <gsl/gsl_math.h>
#include <png.h>

#include "coreUtils/errorReport.h"
#include "coreUtils/strConstants.h"

#include "image.h"

//! image_alloc - allocate an image_ptr structure to hold an image of dimensions (x, y)
//! \param [out] out The image_ptr structure to populate
//! \param [in] x The horizontal size of the image
//! \param [in] y The vertical size of the image

void image_alloc(image_ptr *out, int x, int y) {
    const int j = x * y;

    out->xsize = x;
    out->ysize = y;
    out->data_w = (double *) malloc(x * y * sizeof(double));
    out->data_red = (double *) malloc(x * y * sizeof(double));
    out->data_grn = (double *) malloc(x * y * sizeof(double));
    out->data_blu = (double *) malloc(x * y * sizeof(double));
    out->data_alpha = (double *) malloc(x * y * sizeof(double));
    for (int i = 0; i < j; i++) out->data_red[i] = 0.0;
    for (int i = 0; i < j; i++) out->data_grn[i] = 0.0;
    for (int i = 0; i < j; i++) out->data_blu[i] = 0.0;
    for (int i = 0; i < j; i++) out->data_alpha[i] = 0.0;
    for (int i = 0; i < j; i++) out->data_w[i] = 0.0;
}

//! image_dealloc - free the storage associated with an image_ptr structure
//! \param [in] in The image_ptr structure to free

void image_dealloc(image_ptr *in) {
    if (in->data_red != NULL) free(in->data_red);
    if (in->data_grn != NULL) free(in->data_grn);
    if (in->data_blu != NULL) free(in->data_blu);
    if (in->data_alpha != NULL) free(in->data_alpha);
    if (in->data_w != NULL) free(in->data_w);

    in->data_red = NULL;
    in->data_grn = NULL;
    in->data_blu = NULL;
    in->data_alpha = NULL;
    in->data_w = NULL;
}

//! image_cp - copy the image contained within an image_ptr structure
//! \param [in] in The image to copy
//! \param [out] out The image_ptr structure to populate with the copied image

void image_cp(image_ptr *in, image_ptr *out) {
    image_alloc(out, in->xsize, in->ysize);
    memcpy(out->data_red, in->data_red, in->xsize * in->ysize * sizeof(double));
    memcpy(out->data_grn, in->data_grn, in->xsize * in->ysize * sizeof(double));
    memcpy(out->data_blu, in->data_blu, in->xsize * in->ysize * sizeof(double));
    memcpy(out->data_alpha, in->data_alpha, in->xsize * in->ysize * sizeof(double));
    memcpy(out->data_w, in->data_w, in->xsize * in->ysize * sizeof(double));
}

//! image_deweight - Divide the pixel data in an image by the weight field. This is useful if N images have been
//! co-added into the pixel data, and the <data_w> structure member contains the number of images which have been
//! added together. The resulting image is then properly normalised.
//! \param [in|out] out The image to deweight

void image_deweight(image_ptr *out) {
    int i, j = out->xsize * out->ysize;
    for (i = 0; i < j; i++) {
        out->data_red[i] /= out->data_w[i];
        if (!gsl_finite(out->data_red[i])) out->data_red[i] = 0.0;
    }
    for (i = 0; i < j; i++) {
        out->data_grn[i] /= out->data_w[i];
        if (!gsl_finite(out->data_grn[i])) out->data_grn[i] = 0.0;
    }
    for (i = 0; i < j; i++) {
        out->data_blu[i] /= out->data_w[i];
        if (!gsl_finite(out->data_blu[i])) out->data_blu[i] = 0.0;
    }
    for (i = 0; i < j; i++) {
        out->data_alpha[i] /= out->data_w[i];
        if (!gsl_finite(out->data_alpha[i])) out->data_alpha[i] = 0.0;
    }
}

//! image_get - Read a PNG image from disk and convert it into an image_ptr structure. All types of PNG image (paletted,
//! greyscale, RGB, with or without transparency, and with any number of bits per pixel) are converted into red, green,
//! blue and alpha components in the range 0-255.
//! \param [in] filename The filename of the PNG image to read
//! \return image_ptr structure containing the pixel data. If the image could not be read, it has dimensions of -1.

image_ptr image_get(const char *filename) {
    // Output structure to hold the image that we're about to read
    image_ptr output;
    output.xsize = output.ysize = -1;
    output.data_red = output.data_grn = output.data_blu = output.data_alpha = output.data_w = NULL;

    // Open the PNG image file
    FILE *infile = fopen(filename, "rb");
    if (infile == NULL) {
        fprintf(stderr, "ERROR: Cannot open input file %s\n", filename);
        return output;
    }

    // Pointers to the uncompressed image, and to each row within it. These are volatile, because they are changed after
    // the call to <setjmp>, and we need to free them if libpng jumps back there to report an error.
    unsigned char *volatile data = NULL;
    png_bytep *volatile row_ptrs = NULL;

    // Initialise libpng data structures
    png_infop info_ptr = NULL;
    png_structp png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (png_ptr != NULL) info_ptr = png_create_info_struct(png_ptr);
    if (info_ptr == NULL) {
        stch_error("Out of memory");
        png_destroy_read_struct(&png_ptr, NULL, NULL);
        fclose(infile);
        return output;
    }

    // If libpng encounters an error, it jumps back to this point
    if (setjmp(png_jmpbuf(png_ptr))) {
        stch_error("Unexpected error in libpng while trying to decode PNG image file");
        goto finalise;
    }

    // Let libpng read the header of the image file
    png_init_io(png_ptr, infile);
    png_read_info(png_ptr, info_ptr);

    const int width = (int) png_get_image_width(png_ptr, info_ptr);
    const int height = (int) png_get_image_height(png_ptr, info_ptr);
    const int depth = png_get_bit_depth(png_ptr, info_ptr);
    const int colour_type = png_get_color_type(png_ptr, info_ptr);

    if (DEBUG) {
        snprintf(temp_err_string, FNAME_LENGTH, "Size %dx%d; depth %d; colour type %d",
                 width, height, depth, colour_type);
        stch_log(temp_err_string);
    }

    // Ask libpng to convert whatever type of image this is into 8-bit RGBA
    png_set_expand(png_ptr); // Expand palettes, fewer than 8 bits per pixel, and transparent colours
    png_set_strip_16(png_ptr); // Convert 16 bits per component to 8 bits
    png_set_gray_to_rgb(png_ptr); // Convert greyscale to RGB
    png_set_add_alpha(png_ptr, 255, PNG_FILLER_AFTER); // Images without transparency are opaque
    png_set_interlace_handling(png_ptr);
    png_read_update_info(png_ptr, info_ptr);

    // Allocate block of memory for uncompressed image
    const size_t row_bytes = png_get_rowbytes(png_ptr, info_ptr);
    data = malloc(row_bytes * height);
    row_ptrs = (png_bytep *) malloc(height * sizeof(png_bytep));
    if ((data == NULL) || (row_ptrs == NULL)) {
        stch_error("Out of memory");
        goto finalise;
    }

    // libpng requires a separate pointer to each row of image
    for (int i = 0; i < height; i++) row_ptrs[i] = data + row_bytes * i;

    // Get uncompressed image
    png_read_image(png_ptr, row_ptrs);
    png_read_end(png_ptr, NULL);

    // Put all necessary information into the output data structure
    image_alloc(&output, width, height);
    for (int i = 0; i < width * height; i++) {
        output.data_w[i] = 1;
        output.data_red[i] = data[4 * i + 0];
        output.data_grn[i] = data[4 * i + 1];
        output.data_blu[i] = data[4 * i + 2];
        output.data_alpha[i] = data[4 * i + 3];
    }

finalise:
    free(data);
    free(row_ptrs);
    png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
    fclose(infile);
    return output;
}
