/*****************************************************************************
 * face_image.h : A face drawn in code, for the tests that need a detection
 *****************************************************************************
 * Copyright (C) 2025 VideoLAN
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 *
 * The picture is integer arithmetic only, so it is the same on every platform.
 *****************************************************************************/

#pragma once

#include <cstddef>
#include <vector>

static constexpr int FACE_IMAGE_WIDTH = 96;
static constexpr int FACE_IMAGE_HEIGHT = 96;
static constexpr int FACE_IMAGE_STEP = FACE_IMAGE_WIDTH * 3;

/* The drawn face, from the brows to the chin: the box a detector is expected to find. */
static constexpr int FACE_IMAGE_BOX_X = 20;
static constexpr int FACE_IMAGE_BOX_Y = 30;
static constexpr int FACE_IMAGE_BOX_W = 56;
static constexpr int FACE_IMAGE_BOX_H = 56;

struct face_image_color
{
    unsigned char i_blue, i_green, i_red;
};

static inline void face_image_set( std::vector<unsigned char> &image, const int i_x, const int i_y,
                                   const face_image_color color )
{
    unsigned char *p = &image[ static_cast<size_t> ( i_y ) * FACE_IMAGE_STEP + static_cast<size_t> ( i_x ) * 3 ];
    p[0] = color.i_blue;
    p[1] = color.i_green;
    p[2] = color.i_red;
}

/* the ellipse is centred on (i_cx, i_cy) with the radii i_rx and i_ry */
static inline void face_image_ellipse( std::vector<unsigned char> &image, const int i_cx, const int i_cy,
                                       const int i_rx, const int i_ry, const face_image_color color )
{
    for ( int i_y = i_cy - i_ry; i_y <= i_cy + i_ry; i_y++ )
        for ( int i_x = i_cx - i_rx; i_x <= i_cx + i_rx; i_x++ )
        {
            const int i_dx = i_x - i_cx;
            const int i_dy = i_y - i_cy;
            if ( i_x >= 0 && i_x < FACE_IMAGE_WIDTH && i_y >= 0 && i_y < FACE_IMAGE_HEIGHT &&
                 i_dx * i_dx * i_ry * i_ry + i_dy * i_dy * i_rx * i_rx <= i_rx * i_rx * i_ry * i_ry )
                face_image_set( image, i_x, i_y, color );
        }
}

static inline void face_image_rectangle( std::vector<unsigned char> &image, const int i_left, const int i_top,
                                         const int i_width, const int i_height, const face_image_color color )
{
    for ( int i_y = i_top; i_y < i_top + i_height; i_y++ )
        for ( int i_x = i_left; i_x < i_left + i_width; i_x++ )
            face_image_set( image, i_x, i_y, color );
}

/* the skin gets darker towards the sides of the face and towards the chin */
static inline void face_image_skin( std::vector<unsigned char> &image, const int i_cx, const int i_cy,
                                    const int i_rx, const int i_ry )
{
    for ( int i_y = i_cy - i_ry; i_y <= i_cy + i_ry; i_y++ )
        for ( int i_x = i_cx - i_rx; i_x <= i_cx + i_rx; i_x++ )
        {
            const int i_dx = i_x - i_cx;
            const int i_dy = i_y - i_cy;
            if ( i_dx * i_dx * i_ry * i_ry + i_dy * i_dy * i_rx * i_rx > i_rx * i_rx * i_ry * i_ry )
                continue;

            const int i_shade = 60 * i_dx * i_dx / ( i_rx * i_rx ) + 30 * ( i_dy > 0 ? i_dy * i_dy : 0 ) / ( i_ry * i_ry );
            face_image_set( image, i_x, i_y, { static_cast<unsigned char> ( 140 - i_shade ),
                                               static_cast<unsigned char> ( 180 - i_shade ),
                                               static_cast<unsigned char> ( 235 - i_shade ) } );
        }
}

static inline std::vector<unsigned char> face_image_create()
{
    std::vector<unsigned char> image( static_cast<size_t> ( FACE_IMAGE_STEP ) * FACE_IMAGE_HEIGHT );
    face_image_rectangle( image, 0, 0, FACE_IMAGE_WIDTH, FACE_IMAGE_HEIGHT, { 150, 120, 80 } );

    face_image_ellipse( image, 48, 42, 30, 32, { 20, 30, 45 } );
    face_image_skin( image, 48, 58, 28, 28 );

    face_image_ellipse( image, 36, 50, 7, 4, { 245, 245, 245 } );
    face_image_ellipse( image, 60, 50, 7, 4, { 245, 245, 245 } );
    face_image_ellipse( image, 36, 50, 3, 3, { 60, 40, 20 } );
    face_image_ellipse( image, 60, 50, 3, 3, { 60, 40, 20 } );
    face_image_ellipse( image, 36, 50, 1, 1, { 0, 0, 0 } );
    face_image_ellipse( image, 60, 50, 1, 1, { 0, 0, 0 } );

    face_image_rectangle( image, 28, 42, 16, 3, { 20, 30, 45 } );
    face_image_rectangle( image, 52, 42, 16, 3, { 20, 30, 45 } );

    face_image_rectangle( image, 47, 52, 3, 12, { 100, 140, 190 } );
    face_image_ellipse( image, 48, 66, 5, 2, { 90, 125, 170 } );

    face_image_ellipse( image, 48, 75, 9, 3, { 60, 60, 170 } );
    face_image_rectangle( image, 39, 75, 19, 1, { 30, 30, 90 } );
    return image;
}
