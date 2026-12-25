/*****************************************************************************
 * test_facedetection.cpp : Tests of the face detection logic that need no VLC
 *****************************************************************************
 * Copyright (C) 2025 VideoLAN
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 *****************************************************************************/

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>
#include <vector>

#include "facedetectcnn.h"
#include "facedetection_util.h"
#include "face_image.h"

static int g_failures = 0;

/* unlike assert() this does not depend on NDEBUG */
#define CHECK( condition ) \
    do { \
        if ( !( condition ) ) \
        { \
            fprintf( stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition ); \
            g_failures++; \
        } \
    } while ( 0 )

static void write_face( unsigned char *p_buffer, const int i_index,
                        const short i_confidence, const short i_x, const short i_y, const short i_w, const short i_h )
{
    short *p = reinterpret_cast<short*> ( p_buffer + 4 ) + 16 * i_index;
    p[0] = i_confidence;
    p[1] = i_x;
    p[2] = i_y;
    p[3] = i_w;
    p[4] = i_h;
}

static void test_faces_found_then_none()
{
    alignas( 16 ) unsigned char p_buffer[FACEDETECTION_RESULT_BUFFER_SIZE] = {};
    int *p_results = reinterpret_cast<int*> ( p_buffer );
    face_detection_t p_faces[MAX_FACES_TRACKED] = {};

    p_results[0] = 2;
    write_face( p_buffer, 0, 90, -5, 7, 30, 40 );
    write_face( p_buffer, 1, 80, 1, 2, 3, 4 );
    CHECK( facedetection_read_faces( p_results, p_faces ) == 2 );
    CHECK( p_faces[0].s_x == -5 );
    CHECK( p_faces[0].s_y == 7 );
    CHECK( p_faces[0].i_confidence == 90 );
    CHECK( p_faces[1].s_h == 4 );

    p_results[0] = 0;
    CHECK( facedetection_read_faces( p_results, p_faces ) == 0 );
    p_results[0] = -1;
    CHECK( facedetection_read_faces( p_results, p_faces ) == 0 );
    CHECK( facedetection_read_faces( nullptr, p_faces ) == 0 );
}

static void test_face_count_is_clamped()
{
    alignas( 16 ) unsigned char p_buffer[FACEDETECTION_RESULT_BUFFER_SIZE] = {};
    int *p_results = reinterpret_cast<int*> ( p_buffer );
    face_detection_t p_faces[MAX_FACES_TRACKED + 2] = {};

    p_results[0] = 200;
    for ( int i_i = 0; i_i < 200; i_i++ )
        write_face( p_buffer, i_i, 99, 1, 1, 1, 1 );

    CHECK( facedetection_read_faces( p_results, p_faces ) == MAX_FACES_TRACKED );
    CHECK( p_faces[MAX_FACES_TRACKED].i_confidence == 0 );
    CHECK( p_faces[MAX_FACES_TRACKED + 1].i_confidence == 0 );

    p_results[0] = 0x7fffffff;
    CHECK( facedetection_read_faces( p_results, p_faces ) == MAX_FACES_TRACKED );
}

static void test_visible_face()
{
    face_detection_t p_faces[2] = { { 0, 0, 1, 1, 10 }, { 0, 0, 1, 1, 60 } };
    CHECK( facedetection_has_visible_face( p_faces, 2, 50 ) );
    CHECK( !facedetection_has_visible_face( p_faces, 1, 50 ) );
    CHECK( !facedetection_has_visible_face( p_faces, 0, 0 ) );
}

/* Frame whose buffer is exactly i_stride * i_height bytes, so that the sanitizers see every stray write.
 * Without an explicit stride the rows have no padding. */
class frame
{
public:
    frame( const int i_width, const int i_height, const int i_row_bytes = 0 ) : i_width( i_width ), i_height( i_height ),
        i_stride( i_row_bytes != 0 ? i_row_bytes : i_width * 3 ),
        p_pixels( static_cast<size_t> ( i_stride ) * i_height, 0 ) {}

    bool drawn( const int i_x, const int i_y ) const
    {
        const uint8_t *p = &p_pixels[ static_cast<size_t> ( i_y ) * i_stride + static_cast<size_t> ( i_x ) * 3 ];
        return p[0] != 0 || p[1] != 0 || p[2] != 0;
    }

    void fill_padding( const uint8_t i_value )
    {
        for ( int i_y = 0; i_y < i_height; i_y++ )
            for ( int i_i = i_width * 3; i_i < i_stride; i_i++ )
                p_pixels[ static_cast<size_t> ( i_y ) * i_stride + i_i ] = i_value;
    }

    bool padding_is( const uint8_t i_value ) const
    {
        for ( int i_y = 0; i_y < i_height; i_y++ )
            for ( int i_i = i_width * 3; i_i < i_stride; i_i++ )
                if ( p_pixels[ static_cast<size_t> ( i_y ) * i_stride + i_i ] != i_value )
                    return false;
        return true;
    }

    /* whether every drawn pixel is inside [i_left, i_right) x [i_top, i_bottom) */
    bool drawn_only_inside( const int i_left, const int i_top, const int i_right, const int i_bottom ) const
    {
        for ( int i_y = 0; i_y < i_height; i_y++ )
            for ( int i_x = 0; i_x < i_width; i_x++ )
                if ( drawn( i_x, i_y ) && ( i_x < i_left || i_x >= i_right || i_y < i_top || i_y >= i_bottom ) )
                    return false;
        return true;
    }

    int count() const
    {
        int i_count = 0;
        for ( int i_y = 0; i_y < i_height; i_y++ )
            for ( int i_x = 0; i_x < i_width; i_x++ )
                i_count += drawn( i_x, i_y ) ? 1 : 0;
        return i_count;
    }

    /* the box is given in a downscaled picture of i_downscale_width x i_downscale_height */
    void draw( const int i_x, const int i_y, const int i_w, const int i_h, const unsigned int i_thickness,
               const int i_downscale_width, const int i_downscale_height )
    {
        const unsigned int p_color[3] = { 255, 255, 255 };
        draw_rectangle( p_pixels.data(), i_x, i_y, i_w, i_h, i_width, i_height, i_stride,
                        i_downscale_width, i_downscale_height, p_color, i_thickness );
    }

    /* the downscaled picture is the frame itself, so the scale factor is 1 */
    void draw( const int i_x, const int i_y, const int i_w, const int i_h, const unsigned int i_thickness )
    {
        draw( i_x, i_y, i_w, i_h, i_thickness, i_width, i_height );
    }

    int i_width, i_height, i_stride;
    std::vector<uint8_t> p_pixels;
};

static void test_negative_box_stays_at_the_top_left()
{
    frame f( 100, 100 );
    f.draw( -10, -10, 30, 30, 1 );

    CHECK( f.drawn( 0, 0 ) );
    CHECK( f.drawn( 10, 0 ) );
    CHECK( f.drawn( 0, 10 ) );
    CHECK( f.drawn_only_inside( 0, 0, 20, 20 ) );
    CHECK( !f.drawn( 99, 99 ) );
    CHECK( !f.drawn( 99, 0 ) );
    CHECK( !f.drawn( 0, 99 ) );

    frame g( 100, 100 );
    g.draw( -50, 40, 20, 10, 2 ); // fully off the left edge
    CHECK( g.count() == 0 );
}

static void test_box_scales_and_clips_at_the_far_edges()
{
    frame f( 200, 100 );
    f.draw( 75, 10, 50, 25, 1, 100, 25 ); // scale 2 across and 4 down: [150, 250) x [40, 140) before clipping
    CHECK( f.drawn_only_inside( 150, 40, 200, 100 ) );
    CHECK( f.drawn( 150, 40 ) );
    CHECK( f.drawn( 199, 99 ) );
}

static void test_scale_factors_differ_across_and_down()
{
    frame f( 200, 100 );
    f.draw( 10, 5, 20, 10, 1, 100, 25 ); // scale 2 across and 4 down: exactly [20, 60) x [20, 60)
    CHECK( f.drawn_only_inside( 20, 20, 60, 60 ) );
    CHECK( f.drawn( 20, 20 ) );
    CHECK( f.drawn( 59, 20 ) );
    CHECK( f.drawn( 20, 59 ) );
    CHECK( f.drawn( 59, 59 ) );
    CHECK( !f.drawn( 30, 30 ) );
    CHECK( f.count() == 40 * 40 - 38 * 38 );
}

static void test_rows_are_stepped_by_the_stride()
{
    const unsigned char i_sentinel = 0xAB;
    frame f( 50, 20, 50 * 3 + 16 );
    f.fill_padding( i_sentinel );
    f.draw( 30, 5, 20, 10, 2 ); // reaches the right edge, where the padding starts

    CHECK( f.drawn( 30, 5 ) );
    CHECK( f.drawn( 49, 5 ) );
    CHECK( f.drawn( 30, 14 ) );
    CHECK( f.drawn( 49, 14 ) );
    CHECK( f.drawn_only_inside( 30, 5, 50, 15 ) );
    CHECK( f.count() == 20 * 10 - 16 * 6 );
    CHECK( f.padding_is( i_sentinel ) );
}

static void test_thickness_is_limited_to_the_box()
{
    frame f( 100, 100 );
    f.draw( 20, 20, 10, 10, 4000000000u );
    CHECK( f.drawn_only_inside( 20, 20, 30, 30 ) );
    CHECK( f.count() == 100 );

    frame g( 100, 100 );
    g.draw( 0, 0, 3, 3, 5 ); // the thickness is larger than the bottom and right edge coordinates
    CHECK( g.drawn_only_inside( 0, 0, 3, 3 ) );
    CHECK( g.count() == 9 );

    frame h( 100, 100 );
    h.draw( 20, 20, 40, 40, 2 );
    CHECK( h.drawn( 20, 20 ) );
    CHECK( h.drawn( 21, 21 ) );
    CHECK( !h.drawn( 22, 22 ) );
    CHECK( h.drawn( 59, 59 ) );
    CHECK( h.count() == 40 * 40 - 36 * 36 );
}

static void test_border_color()
{
    unsigned int p_rgb[3] = {};
    CHECK( !facedetection_parse_color( "#GGHHII", p_rgb ) );
    CHECK( !facedetection_parse_color( "GGHHII", p_rgb ) );
    CHECK( !facedetection_parse_color( "#00FF0", p_rgb ) );
    CHECK( !facedetection_parse_color( "#00FF000", p_rgb ) );
    CHECK( !facedetection_parse_color( "+1+1+1", p_rgb ) );
    CHECK( !facedetection_parse_color( "#00FF0G", p_rgb ) );
    CHECK( !facedetection_parse_color( "", p_rgb ) );

    CHECK( facedetection_parse_color( "#00FF00", p_rgb ) );
    CHECK( p_rgb[0] == 0 && p_rgb[1] == 255 && p_rgb[2] == 0 );
    CHECK( facedetection_parse_color( "12ab7F", p_rgb ) );
    CHECK( p_rgb[0] == 0x12 && p_rgb[1] == 0xab && p_rgb[2] == 0x7f );
}

static void test_downscale_size()
{
    size_t i_size = 0;
    CHECK( !facedetection_downscale_buffer_size( 40000, 40000, &i_size ) );
    CHECK( !facedetection_downscale_buffer_size( 4097, 240, &i_size ) );
    CHECK( !facedetection_downscale_buffer_size( 320, 4097, &i_size ) );
    CHECK( !facedetection_downscale_buffer_size( 0, 240, &i_size ) );
    CHECK( !facedetection_downscale_buffer_size( 320, -1, &i_size ) );
    CHECK( !facedetection_downscale_buffer_size( ( int64_t( 1 ) << 32 ) + 320, 240, &i_size ) );
    CHECK( !facedetection_downscale_buffer_size( 320, ( int64_t( 1 ) << 32 ) + 240, &i_size ) );

    CHECK( facedetection_downscale_buffer_size( 4096, 4096, &i_size ) );
    CHECK( i_size == size_t( 4096 ) * 4096 * 3 );
    CHECK( facedetection_downscale_buffer_size( 1, 1, &i_size ) );
    CHECK( i_size == 3 );
}

static void test_blob_size_does_not_overflow()
{
    CDataBlob<float> blob;
    blob.rows = 70000;
    blob.cols = 70000;
    blob.channelStep = 128;
    CHECK( blob.byteSize() == size_t( 70000 ) * 70000 * 128 );
    blob.rows = blob.cols = 0;
}

static void test_failed_allocation_throws()
{
    CDataBlob<float> blob;
    bool b_thrown = false;
    try
    {
        blob.create( 1 << 23, 1 << 23, 32 );
    } catch ( const std::bad_alloc & )
    {
        b_thrown = true;
    }
    CHECK( b_thrown );
    CHECK( blob.data == nullptr );
    CHECK( blob.rows == 0 && blob.cols == 0 && blob.channels == 0 && blob.channelStep == 0 );
    CHECK( blob.isEmpty() );

    b_thrown = false;
    try
    {
        CDataBlob<float> too_big( 1 << 23, 1 << 23, 32 );
    } catch ( const std::bad_alloc & )
    {
        b_thrown = true;
    }
    CHECK( b_thrown );

    CDataBlob<float> small;
    CHECK( small.create( 4, 4, 3 ) );
    CHECK( small.data != nullptr );
}

static constexpr float DETECTION_SCORE_THRESHOLD = 0.5f;
static constexpr float DETECTION_MINIMUM_IOU = 0.5f;
static constexpr size_t RESULT_BUFFER_MAX_FACES = 1024;

/* intersection over union of two boxes given as x, y, width, height */
static float box_iou( const int i_ax, const int i_ay, const int i_aw, const int i_ah,
                      const int i_bx, const int i_by, const int i_bw, const int i_bh )
{
    const int i_left = std::max( i_ax, i_bx );
    const int i_top = std::max( i_ay, i_by );
    const int i_right = std::min( i_ax + i_aw, i_bx + i_bw );
    const int i_bottom = std::min( i_ay + i_ah, i_by + i_bh );
    if ( i_right <= i_left || i_bottom <= i_top )
        return 0.0f;

    const float f_intersection = static_cast<float> ( i_right - i_left ) * static_cast<float> ( i_bottom - i_top );
    const float f_union = static_cast<float> ( i_aw ) * i_ah + static_cast<float> ( i_bw ) * i_bh - f_intersection;
    return f_intersection / f_union;
}

static void test_detection_links_through_the_header()
{
    std::vector<unsigned char> p_image = face_image_create();
    const std::vector<FaceRect> faces = objectdetect_cnn( p_image.data(), FACE_IMAGE_WIDTH, FACE_IMAGE_HEIGHT,
                                                          FACE_IMAGE_STEP );

    bool b_face_found = false;
    for ( const FaceRect &face : faces )
        if ( face.score >= DETECTION_SCORE_THRESHOLD &&
             box_iou( face.x, face.y, face.w, face.h, FACE_IMAGE_BOX_X, FACE_IMAGE_BOX_Y, FACE_IMAGE_BOX_W,
                      FACE_IMAGE_BOX_H ) >= DETECTION_MINIMUM_IOU )
            b_face_found = true;
    CHECK( b_face_found );

    alignas( 16 ) unsigned char p_buffer[FACEDETECTION_RESULT_BUFFER_SIZE] = {};
    int *p_results = facedetect_cnn( p_buffer, p_image.data(), FACE_IMAGE_WIDTH, FACE_IMAGE_HEIGHT, FACE_IMAGE_STEP );
    CHECK( p_results != nullptr );
    if ( p_results == nullptr )
        return;

    const int i_expected_count = static_cast<int> ( std::min( faces.size(), RESULT_BUFFER_MAX_FACES ) );
    CHECK( p_results[0] == i_expected_count );
    for ( int i_i = 0; i_i < i_expected_count && i_i < p_results[0]; i_i++ )
    {
        const FaceRect &face = faces[ i_i ];
        const short *p = reinterpret_cast<const short*> ( p_results + 1 ) + 16 * i_i;
        CHECK( p[0] == static_cast<short> ( face.score * 100 ) );
        CHECK( p[1] == face.x );
        CHECK( p[2] == face.y );
        CHECK( p[3] == face.w );
        CHECK( p[4] == face.h );
        for ( int i_landmark = 0; i_landmark < 10; i_landmark++ )
            CHECK( p[ 5 + i_landmark ] == face.lm[ i_landmark ] );
    }
}

int main()
{
    test_faces_found_then_none();
    test_face_count_is_clamped();
    test_visible_face();
    test_negative_box_stays_at_the_top_left();
    test_box_scales_and_clips_at_the_far_edges();
    test_scale_factors_differ_across_and_down();
    test_rows_are_stepped_by_the_stride();
    test_thickness_is_limited_to_the_box();
    test_border_color();
    test_downscale_size();
    test_blob_size_does_not_overflow();
    test_failed_allocation_throws();
    test_detection_links_through_the_header();

    if ( g_failures != 0 )
    {
        fprintf( stderr, "%d check(s) failed\n", g_failures );
        return 1;
    }
    return 0;
}
