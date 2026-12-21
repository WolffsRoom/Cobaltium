/*
 * VitaBrowser additions to vitaGL (LGPL-3.0, like the rest of vitaGL).
 * GLES 2.0 core entry points Chromium/Skia resolve and vitaGL lacked.
 * Each one answers from vitaGL's real state; where the GXM hardware has no
 * such feature the GLES-defined error is raised, nothing pretends to work.
 */
#include "shared.h"
#ifndef GL_RENDERBUFFER_WIDTH
#define GL_RENDERBUFFER_WIDTH 0x8D42
#define GL_RENDERBUFFER_HEIGHT 0x8D43
#define GL_RENDERBUFFER_INTERNAL_FORMAT 0x8D44
#define GL_RENDERBUFFER_RED_SIZE 0x8D50
#define GL_RENDERBUFFER_GREEN_SIZE 0x8D51
#define GL_RENDERBUFFER_BLUE_SIZE 0x8D52
#define GL_RENDERBUFFER_ALPHA_SIZE 0x8D53
#define GL_RENDERBUFFER_DEPTH_SIZE 0x8D54
#define GL_RENDERBUFFER_STENCIL_SIZE 0x8D55
#endif

/* ---- live object names (vitaGL names are object addresses) ---- */
#define VB_NAME_SLOTS 8192 /* per set, open addressing, power of two */
static GLuint vb_names[2][VB_NAME_SLOTS];
static const GLuint VB_TOMB = 0xFFFFFFFFu;
static unsigned vb_hash(GLuint n) { return (n >> 3) * 2654435761u & (VB_NAME_SLOTS - 1); }
void vb_name_add(int set, GLuint name) {
	if (!name)
		return;
	unsigned h = vb_hash(name), tomb = VB_NAME_SLOTS;
	for (unsigned k = 0; k < VB_NAME_SLOTS; k++, h = (h + 1) & (VB_NAME_SLOTS - 1)) {
		GLuint v = vb_names[set][h];
		if (v == name)
			return;
		if (v == VB_TOMB && tomb == VB_NAME_SLOTS)
			tomb = h;
		if (v == 0) {
			vb_names[set][tomb != VB_NAME_SLOTS ? tomb : h] = name;
			return;
		}
	}
	if (tomb != VB_NAME_SLOTS)
		vb_names[set][tomb] = name;
}
static int vb_name_find(int set, GLuint name) {
	unsigned h = vb_hash(name);
	for (unsigned k = 0; k < VB_NAME_SLOTS; k++, h = (h + 1) & (VB_NAME_SLOTS - 1)) {
		GLuint v = vb_names[set][h];
		if (v == name)
			return (int)h;
		if (v == 0)
			return -1;
	}
	return -1;
}
void vb_name_del(int set, GLuint name) {
	int h = vb_name_find(set, name);
	if (h >= 0)
		vb_names[set][h] = VB_TOMB;
}
GLboolean glIsBuffer(GLuint buffer) {
	return buffer && vb_name_find(0, buffer) >= 0 ? GL_TRUE : GL_FALSE;
}
GLboolean glIsVertexArray(GLuint array) {
	return array && vb_name_find(1, array) >= 0 ? GL_TRUE : GL_FALSE;
}

/* ---- texture parameters ---- */
void glTexParameterfv(GLenum target, GLenum pname, const GLfloat *params) {
	glTexParameterf(target, pname, params[0]);
}

static texture *vb_bound_texture(GLenum target) {
	texture_unit *tex_unit = &texture_units[server_texture_unit];
	switch (target) {
	case GL_TEXTURE_2D:
		return &texture_slots[tex_unit->tex_id[0]];
	case GL_TEXTURE_CUBE_MAP:
		return &texture_slots[tex_unit->tex_id[2]];
	default:
		return NULL;
	}
}
static GLint vb_wrap(SceGxmTextureAddrMode m) {
	switch (m) {
	case SCE_GXM_TEXTURE_ADDR_REPEAT:
		return GL_REPEAT;
	case SCE_GXM_TEXTURE_ADDR_MIRROR:
		return GL_MIRRORED_REPEAT;
	case SCE_GXM_TEXTURE_ADDR_MIRROR_CLAMP:
		return GL_MIRROR_CLAMP_EXT;
	default:
		return GL_CLAMP_TO_EDGE;
	}
}
void glGetTexParameteriv(GLenum target, GLenum pname, GLint *params) {
	THREAD_SAFE()

	texture *tex = vb_bound_texture(target);
	if (!tex) {
		SET_GL_ERROR_WITH_VALUE(GL_INVALID_ENUM, target)
	}
	int lin = tex->min_filter == SCE_GXM_TEXTURE_FILTER_LINEAR;
	int mip_lin = tex->mip_filter == SCE_GXM_TEXTURE_MIP_FILTER_ENABLED;
	switch (pname) {
	case GL_TEXTURE_MIN_FILTER:
		if (!tex->use_mips)
			*params = lin ? GL_LINEAR : GL_NEAREST;
		else if (lin)
			*params = mip_lin ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_NEAREST;
		else
			*params = mip_lin ? GL_NEAREST_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST;
		break;
	case GL_TEXTURE_MAG_FILTER:
		*params = tex->mag_filter == SCE_GXM_TEXTURE_FILTER_LINEAR ? GL_LINEAR : GL_NEAREST;
		break;
	case GL_TEXTURE_WRAP_S:
		*params = target == GL_TEXTURE_CUBE_MAP ? GL_CLAMP_TO_EDGE : vb_wrap(tex->u_mode);
		break;
	case GL_TEXTURE_WRAP_T:
		*params = target == GL_TEXTURE_CUBE_MAP ? GL_CLAMP_TO_EDGE : vb_wrap(tex->v_mode);
		break;
	case GL_TEXTURE_MAX_ANISOTROPY_EXT:
		*params = 1;
		break;
	default:
		SET_GL_ERROR_WITH_VALUE(GL_INVALID_ENUM, pname)
	}
}
void glGetTexParameterfv(GLenum target, GLenum pname, GLfloat *params) {
	GLint v = 0;
	GLenum before = vgl_error;
	vgl_error = GL_NO_ERROR;
	glGetTexParameteriv(target, pname, &v);
	if (vgl_error == GL_NO_ERROR) {
		*params = (GLfloat)v;
		vgl_error = before;
	}
}

/* GXM cannot update part of a compressed texture in place; GLES 2.0 lets an
 * implementation reject CompressedTexSubImage2D with INVALID_OPERATION
 * (OES_compressed_ETC1_RGB8_texture does exactly that). */
void glCompressedTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLsizei imageSize, const void *data) {
	(void)target; (void)level; (void)xoffset; (void)yoffset; (void)width; (void)height; (void)format; (void)imageSize; (void)data;
	SET_GL_ERROR(GL_INVALID_OPERATION)
}

/* ---- renderbuffers: vitaGL keeps depth/stencil renderbuffers only ---- */
void glGetRenderbufferParameteriv(GLenum target, GLenum pname, GLint *params) {
	THREAD_SAFE()

	if (target != GL_RENDERBUFFER) {
		SET_GL_ERROR_WITH_VALUE(GL_INVALID_ENUM, target)
	}
	renderbuffer *rb = active_rb;
	if (!rb) {
		SET_GL_ERROR(GL_INVALID_OPERATION)
	}
	int depth = rb->width > 0 && rb->internal_format != GL_STENCIL_INDEX8;
	switch (pname) {
	case GL_RENDERBUFFER_WIDTH:
		*params = rb->width;
		break;
	case GL_RENDERBUFFER_HEIGHT:
		*params = rb->height;
		break;
	case GL_RENDERBUFFER_INTERNAL_FORMAT:
		*params = rb->internal_format;
		break;
	case GL_RENDERBUFFER_RED_SIZE:
	case GL_RENDERBUFFER_GREEN_SIZE:
	case GL_RENDERBUFFER_BLUE_SIZE:
	case GL_RENDERBUFFER_ALPHA_SIZE:
		*params = 0;
		break;
	case GL_RENDERBUFFER_DEPTH_SIZE: /* the hidden GXM depth buffer is DF32M(_S8) */
		*params = depth ? 32 : 0;
		break;
	case GL_RENDERBUFFER_STENCIL_SIZE:
		*params = rb->width > 0 && rb->wants_stencil ? 8 : 0;
		break;
	default:
		SET_GL_ERROR_WITH_VALUE(GL_INVALID_ENUM, pname)
	}
}

/* EXT_debug_marker (advertised by vitaGL): markers only annotate the command
 * stream for debuggers and change no GL state. */
void glInsertEventMarkerEXT(GLsizei length, const GLchar *marker) {
	(void)length; (void)marker;
}
