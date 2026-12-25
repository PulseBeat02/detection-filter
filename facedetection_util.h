/*****************************************************************************
 * facedetection_util.h : Face detection filter logic that does not need VLC
 *****************************************************************************
 * Copyright (C) 2025 VideoLAN
 *
 * Authors: Brandon Li <brandonli2006ma@gmail.com>
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin Street, Fifth Floor, Boston MA 02110-1301, USA.
 *****************************************************************************/

#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#define MAX_FACES_TRACKED 128
#define MIN_DOWNSCALE_SIZE 1
#define MAX_DOWNSCALE_SIZE 4096

typedef struct
{
    int s_x, s_y, s_w, s_h;
    unsigned int i_confidence;
} face_detection_t;

/* Parses "RRGGBB" or "#RRGGBB"; returns false unless all six digits are hexadecimal. */
static inline bool facedetection_parse_color( const char *p_text, unsigned int p_rgb[3] )
{
    if ( p_text[0] == '#' )
        p_text++;

    if ( strlen( p_text ) != 6 )
        return false;

    for ( int i_i = 0; i_i < 6; i_i++ )
    {
        if ( !isxdigit( static_cast<unsigned char> ( p_text[ i_i ] ) ) )
            return false;
    }

    for ( int i_i = 0; i_i < 3; i_i++ )
    {
        const char p_hex[3] = { p_text[ i_i * 2 ], p_text[ i_i * 2 + 1 ], '\0' };
        p_rgb[ i_i ] = static_cast<unsigned int> ( strtoul( p_hex, nullptr, 16 ) );
    }

    return true;
}

/* Validates the downscale size and returns the size in bytes of the BGR24 buffer. */
static inline bool facedetection_downscale_buffer_size( const int64_t i_width, const int64_t i_height,
                                                        size_t *p_size )
{
    if ( i_width < MIN_DOWNSCALE_SIZE || i_width > MAX_DOWNSCALE_SIZE ||
         i_height < MIN_DOWNSCALE_SIZE || i_height > MAX_DOWNSCALE_SIZE )
        return false;

    *p_size = static_cast<size_t> ( i_width ) * static_cast<size_t> ( i_height ) * 3;
    return true;
}

/* Reads the result buffer of facedetect_cnn into p_faces (room for MAX_FACES_TRACKED).
 * Returns the number of faces stored, 0 when there are none. */
static inline unsigned int facedetection_read_faces( const int *p_results, face_detection_t *p_faces )
{
    if ( !p_results || p_results[0] <= 0 )
        return 0;

    const unsigned int i_count = std::min( static_cast<unsigned int> ( p_results[0] ),
                                           static_cast<unsigned int> ( MAX_FACES_TRACKED ) );
    for ( unsigned int i_i = 0; i_i < i_count; i_i++ )
    {
        const short *p = reinterpret_cast<const short*> ( p_results + 1 ) + 16 * i_i;
        p_faces[ i_i ].i_confidence = p[0];
        p_faces[ i_i ].s_x          = p[1];
        p_faces[ i_i ].s_y          = p[2];
        p_faces[ i_i ].s_w          = p[3];
        p_faces[ i_i ].s_h          = p[4];
    }
    return i_count;
}

static inline bool facedetection_has_visible_face( const face_detection_t *p_faces, const unsigned int i_count,
                                                   const unsigned int i_confidence_threshold )
{
    for ( unsigned int i_i = 0; i_i < i_count; i_i++ )
    {
        if ( p_faces[ i_i ].i_confidence >= i_confidence_threshold )
            return true;
    }
    return false;
}

static inline int facedetection_scale( const int i_value, const float f_scale )
{
    const float f_scaled = static_cast<float> ( i_value ) * f_scale;
    return static_cast<int> ( std::min( std::max( f_scaled, -1.0e9f ), 1.0e9f ) );
}

/* Draws the border of a box given in downscaled coordinates; the part outside of the frame is cut off. */
static inline void draw_rectangle( uint8_t* __restrict p_bgr,
    const int i_x, const int i_y, const int i_w, const int i_h,
    const int i_width, const int i_height, const int i_stride,
    const int i_downscale_width, const int i_downscale_height,
    const unsigned int *p_border_color, const unsigned int i_thickness )
{
    // scale back to original resolution
    const float f_scale_x = static_cast<float> ( i_width ) / i_downscale_width;
    const float f_scale_y = static_cast<float> ( i_height ) / i_downscale_height;
    const int i_scaled_left = facedetection_scale( i_x, f_scale_x );
    const int i_scaled_top  = facedetection_scale( i_y, f_scale_y );

    // clamp the edges to the frame
    const int i_left   = std::min( std::max( i_scaled_left, 0 ), i_width );
    const int i_top    = std::min( std::max( i_scaled_top, 0 ), i_height );
    const int i_right  = std::min( std::max( i_scaled_left + facedetection_scale( i_w, f_scale_x ), 0 ), i_width );
    const int i_bottom = std::min( std::max( i_scaled_top + facedetection_scale( i_h, f_scale_y ), 0 ), i_height );
    const int i_final_w = i_right - i_left;
    const int i_final_h = i_bottom - i_top;
    if ( i_final_w <= 0 || i_final_h <= 0 )
        return;

    // the borders of a box never meet beyond its middle
    const unsigned int i_max_thickness = static_cast<unsigned int> ( std::min( i_final_w, i_final_h ) + 1 ) / 2;
    const unsigned int i_lines = std::min( i_thickness, i_max_thickness );

    // draw borders
    const uint8_t i_r = p_border_color[0];
    const uint8_t i_g = p_border_color[1];
    const uint8_t i_b = p_border_color[2];
    for ( unsigned int i_line = 0; i_line < i_lines; i_line++ ) {
        const size_t i_y_top    = static_cast<size_t> ( i_top + i_line ) * i_stride;
        const size_t i_y_bottom = static_cast<size_t> ( i_bottom - 1 - i_line ) * i_stride;
        for ( int i_i = i_left; i_i < i_right; i_i++ ) {
            p_bgr[ i_y_top    + ( i_i * 3 ) + 0 ] = i_b;
            p_bgr[ i_y_top    + ( i_i * 3 ) + 1 ] = i_g;
            p_bgr[ i_y_top    + ( i_i * 3 ) + 2 ] = i_r;
            p_bgr[ i_y_bottom + ( i_i * 3 ) + 0 ] = i_b;
            p_bgr[ i_y_bottom + ( i_i * 3 ) + 1 ] = i_g;
            p_bgr[ i_y_bottom + ( i_i * 3 ) + 2 ] = i_r;
        }
    }

    for ( unsigned int i_line = 0; i_line < i_lines; i_line++ ) {
        const int i_x_left  = i_left + static_cast<int> ( i_line );
        const int i_x_right = i_right - 1 - static_cast<int> ( i_line );
        for ( int j_j = i_top; j_j < i_bottom; j_j++ ) {
            const size_t i_row = static_cast<size_t> ( j_j ) * i_stride;
            p_bgr[ i_row + ( i_x_left  * 3 ) + 0 ] = i_b;
            p_bgr[ i_row + ( i_x_left  * 3 ) + 1 ] = i_g;
            p_bgr[ i_row + ( i_x_left  * 3 ) + 2 ] = i_r;
            p_bgr[ i_row + ( i_x_right * 3 ) + 0 ] = i_b;
            p_bgr[ i_row + ( i_x_right * 3 ) + 1 ] = i_g;
            p_bgr[ i_row + ( i_x_right * 3 ) + 2 ] = i_r;
        }
    }
}
