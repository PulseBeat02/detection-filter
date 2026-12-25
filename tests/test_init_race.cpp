/*****************************************************************************
 * test_init_race.cpp : The first calls of facedetect_cnn may run at once
 *****************************************************************************
 * Copyright (C) 2025 VideoLAN
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 *
 * This is an executable of its own, so that its first call is the first one
 * of the process. Run it under ThreadSanitizer for a reliable verdict:
 *   meson setup build-tsan -Dbuild_vlc_plugin=false -Dopenmp=false -Db_sanitize=thread
 *   meson test -C build-tsan
 * OpenMP must be off: libgomp is not instrumented for ThreadSanitizer, so its
 * barriers are invisible and the convolution loops would report false races.
 *****************************************************************************/

#include <atomic>
#include <cstdio>
#include <cstring>
#include <functional>
#include <thread>
#include <vector>

#include "facedetectcnn.h"
#include "face_image.h"

static constexpr int THREAD_COUNT = 6;

struct result_buffer
{
    alignas( 16 ) unsigned char p_data[FACEDETECTION_RESULT_BUFFER_SIZE];
};

static void detect( std::vector<unsigned char> &image, result_buffer *p_buffer, std::atomic<int> *p_ready )
{
    memset( p_buffer->p_data, 0, sizeof ( p_buffer->p_data ) );
    p_ready->fetch_add( 1 );
    while ( p_ready->load() < THREAD_COUNT )
        std::this_thread::yield();

    facedetect_cnn( p_buffer->p_data, image.data(), FACE_IMAGE_WIDTH, FACE_IMAGE_HEIGHT, FACE_IMAGE_STEP );
}

int main()
{
    std::vector<unsigned char> image = face_image_create();

    std::vector<result_buffer> buffers( THREAD_COUNT + 1 );
    std::atomic<int> ready( 0 );
    std::vector<std::thread> threads;
    for ( int i_i = 0; i_i < THREAD_COUNT; i_i++ )
        threads.emplace_back( detect, std::ref( image ), &buffers[ i_i ], &ready );
    for ( std::thread &thread : threads )
        thread.join();

    // the reference run comes after all the racing ones
    facedetect_cnn( buffers[THREAD_COUNT].p_data, image.data(), FACE_IMAGE_WIDTH, FACE_IMAGE_HEIGHT, FACE_IMAGE_STEP );

    // without a face the buffers would be all zero and the comparison below would prove nothing
    int i_reference_count = 0;
    memcpy( &i_reference_count, buffers[THREAD_COUNT].p_data, sizeof ( i_reference_count ) );
    if ( i_reference_count <= 0 )
    {
        fprintf( stderr, "the reference run found no face (count %d)\n", i_reference_count );
        return 1;
    }

    int i_failures = 0;
    for ( int i_i = 0; i_i < THREAD_COUNT; i_i++ )
    {
        if ( memcmp( buffers[ i_i ].p_data, buffers[THREAD_COUNT].p_data, sizeof ( buffers[ i_i ].p_data ) ) != 0 )
        {
            fprintf( stderr, "thread %d returned a different result\n", i_i );
            i_failures++;
        }
    }
    return i_failures == 0 ? 0 : 1;
}
