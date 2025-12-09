// Auto-generated RLE-compressed video frames header
#ifndef _VIDEO_FRAMES_H
#define _VIDEO_FRAMES_H

#include <stdint.h>

// RLE compressed frame data
extern const uint8_t video_rle_data[573462];

// Frame offset table (index into video_rle_data)
extern const uint32_t video_frame_offsets[2501];

// Video metadata
extern const uint32_t VIDEO_FRAME_COUNT;
extern const uint32_t VIDEO_FRAME_DELAY_MS;
extern const uint32_t VIDEO_WIDTH;
extern const uint32_t VIDEO_HEIGHT;
extern const uint32_t VIDEO_RLE_DATA_SIZE;

#endif
