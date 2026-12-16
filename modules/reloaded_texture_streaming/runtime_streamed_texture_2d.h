/**************************************************************************/
/*  runtime_streamed_texture_2d.h                                         */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#pragma once

#include "core/variant/callable.h"
#include "scene/resources/texture.h"

#include <atomic>

// A texture made at run time whose mipmaps are streamed by TextureStreaming, as an imported
// StreamedTexture2D's are: its creator hands it the full size and a Callable that returns the
// mipmap chain from a given level down, and TextureStreaming calls it on its I/O thread.
class RuntimeStreamedTexture2D : public Texture2D {
	GDCLASS(RuntimeStreamedTexture2D, Texture2D);

	Callable mip_loader;
	mutable RID texture;
	RID streaming_state;
	Image::Format format = Image::FORMAT_L8;
	int w = 0;
	int h = 0;
	int mipmap_count = 0;
	bool alpha = false;
	bool use_streaming = false;
	int min_lod_override = 0;
	int max_lod_override = 0;
	std::atomic<uint8_t> current_mip = 0;

	Ref<Image> _load_mips(int p_mip) const;
	void _texture_reload(uint8_t p_mip_level);

protected:
	static void _bind_methods();

public:
	Error setup(int p_width, int p_height, Image::Format p_format, int p_mipmap_count, const Callable &p_mip_loader, const Ref<Image> &p_first_image = Ref<Image>());

	void set_min_lod_override(int p_min_lod);
	int get_min_lod_override() const;

	void set_max_lod_override(int p_max_lod);
	int get_max_lod_override() const;

	virtual Image::Format get_format() const override;
	virtual int get_width() const override;
	virtual int get_height() const override;
	virtual RID get_rid() const override;
	virtual bool has_alpha() const override;
	virtual Ref<Image> get_image() const override;

	virtual void draw(RID p_canvas_item, const Point2 &p_pos, const Color &p_modulate = Color(1, 1, 1), bool p_transpose = false) const override;
	virtual void draw_rect(RID p_canvas_item, const Rect2 &p_rect, bool p_tile = false, const Color &p_modulate = Color(1, 1, 1), bool p_transpose = false) const override;
	virtual void draw_rect_region(RID p_canvas_item, const Rect2 &p_rect, const Rect2 &p_src_rect, const Color &p_modulate = Color(1, 1, 1), bool p_transpose = false, bool p_clip_uv = true) const override;

	RuntimeStreamedTexture2D();
	~RuntimeStreamedTexture2D();
};
