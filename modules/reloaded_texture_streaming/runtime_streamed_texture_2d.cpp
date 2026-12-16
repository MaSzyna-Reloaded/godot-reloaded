/**************************************************************************/
/*  runtime_streamed_texture_2d.cpp                                       */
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

#include "runtime_streamed_texture_2d.h"

#include "modules/texture_streaming/texture_streaming.h"

#include "core/config/project_settings.h"
#include "core/io/image.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "servers/rendering/rendering_server.h"

Ref<Image> RuntimeStreamedTexture2D::_load_mips(int p_mip) const {
	Ref<Image> image = mip_loader.call(p_mip);
	ERR_FAIL_COND_V_MSG(image.is_null() || image->is_empty(), Ref<Image>(), vformat("The mipmap loader returned no image for level %d.", p_mip));
	ERR_FAIL_COND_V_MSG(image->get_format() != format, Ref<Image>(), vformat("The mipmap loader returned an image of another format for level %d.", p_mip));
	return image;
}

// Called by TextureStreaming on its I/O thread with the level it wants resident.
void RuntimeStreamedTexture2D::_texture_reload(uint8_t p_mip_level) {
	ERR_FAIL_COND(texture.is_null());

	const uint8_t new_mip = uint8_t(MIN(int(p_mip_level), mipmap_count - 1));
	if (new_mip == current_mip.load()) {
		return;
	}

	Ref<Image> image = _load_mips(new_mip);
	ERR_FAIL_COND(image.is_null());
	current_mip.store(new_mip);

	RID new_texture = RS::get_singleton()->texture_2d_create(image);
	ERR_FAIL_COND(new_texture.is_null());
	RS::get_singleton()->texture_replace_compatible(texture, new_texture);
	// The replacement drops the state: attached again, as StreamedTexture2D does.
	RS::get_singleton()->texture_2d_attach_streaming_state(texture, streaming_state);
}

Error RuntimeStreamedTexture2D::setup(int p_width, int p_height, Image::Format p_format, int p_mipmap_count, const Callable &p_mip_loader, const Ref<Image> &p_first_image) {
	ERR_FAIL_COND_V(p_width <= 0 || p_height <= 0, ERR_INVALID_PARAMETER);
	ERR_FAIL_COND_V(p_mipmap_count <= 0, ERR_INVALID_PARAMETER);
	ERR_FAIL_COND_V(!p_mip_loader.is_valid(), ERR_INVALID_PARAMETER);
	ERR_FAIL_COND_V_MSG(streaming_state.is_valid(), ERR_ALREADY_IN_USE, "The texture is already set up.");

	w = p_width;
	h = p_height;
	format = p_format;
	mipmap_count = p_mipmap_count;
	mip_loader = p_mip_loader;

	int first_mip = 0;
	Ref<Image> image = p_first_image;
	if (image.is_valid()) {
		// A level the creator read ahead: which one, by its size.
		ERR_FAIL_COND_V(image->is_empty() || image->get_format() != format, ERR_INVALID_DATA);
		while (first_mip < mipmap_count - 1 && (MAX(w >> first_mip, 1) > image->get_width() || MAX(h >> first_mip, 1) > image->get_height())) {
			first_mip++;
		}
		ERR_FAIL_COND_V_MSG(MAX(w >> first_mip, 1) != image->get_width() || MAX(h >> first_mip, 1) != image->get_height(), ERR_INVALID_DATA, "The first image is no level of the texture.");
		// Nothing would raise it without streaming: the best level allowed instead.
		const int best_mip = CLAMP(min_lod_override > 0 ? min_lod_override - 1 : 0, 0, mipmap_count - 1);
		if (!use_streaming && first_mip > best_mip) {
			first_mip = best_mip;
			image = _load_mips(first_mip);
			ERR_FAIL_COND_V(image.is_null(), ERR_INVALID_DATA);
		}
	} else {
		// The worst level the settings allow while streamed, as an imported StreamedTexture2D
		// starts; the best allowed otherwise.
		first_mip = min_lod_override > 0 ? min_lod_override - 1 : 0;
		if (use_streaming) {
			const int min_lod = min_lod_override > 0 ? min_lod_override - 1 : int(GLOBAL_GET("rendering/textures/streaming/min_lod"));
			const int max_lod = max_lod_override > 0 ? max_lod_override - 1 : int(GLOBAL_GET("rendering/textures/streaming/max_lod"));
			first_mip = MAX(min_lod, max_lod);
		}
		first_mip = CLAMP(first_mip, 0, mipmap_count - 1);
		image = _load_mips(first_mip);
		ERR_FAIL_COND_V(image.is_null(), ERR_INVALID_DATA);
	}
	alpha = image->detect_alpha() != Image::ALPHA_NONE;
	current_mip.store(uint8_t(first_mip));

	RID new_texture = RS::get_singleton()->texture_2d_create(image);
	ERR_FAIL_COND_V(new_texture.is_null(), ERR_CANT_CREATE);
	if (texture.is_valid()) {
		RS::get_singleton()->texture_replace(texture, new_texture);
	} else {
		texture = new_texture;
	}

	if (use_streaming) {
		streaming_state = TextureStreaming::get_singleton()->texture_configure_streaming(texture, format, w, h,
				min_lod_override, max_lod_override, callable_mp(this, &RuntimeStreamedTexture2D::_texture_reload));
	}

	emit_changed();
	return OK;
}

void RuntimeStreamedTexture2D::set_min_lod_override(int p_min_lod) {
	min_lod_override = p_min_lod;
	if (streaming_state.is_valid()) {
		TextureStreaming::get_singleton()->texture_update(streaming_state, w, h, min_lod_override, max_lod_override);
	}
}

int RuntimeStreamedTexture2D::get_min_lod_override() const {
	return min_lod_override;
}

void RuntimeStreamedTexture2D::set_max_lod_override(int p_max_lod) {
	max_lod_override = p_max_lod;
	if (streaming_state.is_valid()) {
		TextureStreaming::get_singleton()->texture_update(streaming_state, w, h, min_lod_override, max_lod_override);
	}
}

int RuntimeStreamedTexture2D::get_max_lod_override() const {
	return max_lod_override;
}

Image::Format RuntimeStreamedTexture2D::get_format() const {
	return format;
}

int RuntimeStreamedTexture2D::get_width() const {
	return w;
}

int RuntimeStreamedTexture2D::get_height() const {
	return h;
}

RID RuntimeStreamedTexture2D::get_rid() const {
	if (!texture.is_valid()) {
		texture = RS::get_singleton()->texture_2d_placeholder_create();
	}
	return texture;
}

bool RuntimeStreamedTexture2D::has_alpha() const {
	return alpha;
}

// The full chain, from the loader: the texture resident may be any level of it.
Ref<Image> RuntimeStreamedTexture2D::get_image() const {
	if (!mip_loader.is_valid()) {
		return Ref<Image>();
	}
	return _load_mips(0);
}

void RuntimeStreamedTexture2D::draw(RID p_canvas_item, const Point2 &p_pos, const Color &p_modulate, bool p_transpose) const {
	if ((w | h) == 0) {
		return;
	}
	RS::get_singleton()->canvas_item_add_texture_rect(p_canvas_item, Rect2(p_pos, Size2(w, h)), get_rid(), false, p_modulate, p_transpose);
}

void RuntimeStreamedTexture2D::draw_rect(RID p_canvas_item, const Rect2 &p_rect, bool p_tile, const Color &p_modulate, bool p_transpose) const {
	if ((w | h) == 0) {
		return;
	}
	RS::get_singleton()->canvas_item_add_texture_rect(p_canvas_item, p_rect, get_rid(), p_tile, p_modulate, p_transpose);
}

void RuntimeStreamedTexture2D::draw_rect_region(RID p_canvas_item, const Rect2 &p_rect, const Rect2 &p_src_rect, const Color &p_modulate, bool p_transpose, bool p_clip_uv) const {
	if ((w | h) == 0) {
		return;
	}
	RS::get_singleton()->canvas_item_add_texture_rect_region(p_canvas_item, p_rect, get_rid(), p_src_rect, p_modulate, p_transpose, p_clip_uv);
}

void RuntimeStreamedTexture2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("setup", "width", "height", "format", "mipmap_count", "mip_loader", "first_image"), &RuntimeStreamedTexture2D::setup, DEFVAL(Ref<Image>()));

	ClassDB::bind_method(D_METHOD("set_min_lod_override", "min_lod"), &RuntimeStreamedTexture2D::set_min_lod_override);
	ClassDB::bind_method(D_METHOD("get_min_lod_override"), &RuntimeStreamedTexture2D::get_min_lod_override);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "min_lod_override", PROPERTY_HINT_ENUM, "Setting Default,0,1,2,3,4,5,6,7,8,9,10,11,12,13"), "set_min_lod_override", "get_min_lod_override");

	ClassDB::bind_method(D_METHOD("set_max_lod_override", "max_lod"), &RuntimeStreamedTexture2D::set_max_lod_override);
	ClassDB::bind_method(D_METHOD("get_max_lod_override"), &RuntimeStreamedTexture2D::get_max_lod_override);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_lod_override", PROPERTY_HINT_ENUM, "Setting Default,0,1,2,3,4,5,6,7,8,9,10,11,12,13"), "set_max_lod_override", "get_max_lod_override");
}

RuntimeStreamedTexture2D::RuntimeStreamedTexture2D() {
	use_streaming = bool(GLOBAL_GET("rendering/textures/streaming/enabled")) && OS::get_singleton()->get_current_rendering_method() != "gl_compatibility";
}

RuntimeStreamedTexture2D::~RuntimeStreamedTexture2D() {
	if (streaming_state.is_valid()) {
		// Waits for the I/O thread's reloads of this texture to drain before it goes.
		TextureStreaming::get_singleton()->texture_remove(streaming_state);
		streaming_state = RID();
	}
	if (texture.is_valid()) {
		ERR_FAIL_NULL(RenderingServer::get_singleton());
		RS::get_singleton()->free_rid(texture);
	}
}
