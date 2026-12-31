/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2027 GUILLABLOO
as3 - APSys 00.07 */
/* СТРОИМ ПЕНИСЫ В 3Д !!!!!!!!!!!!!! */

#include "as3.h"
#include "key.h"

typedef unsigned char u8;
typedef float f32;

static int my_strlen(const char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static void my_strcpy(char *dst, const char *src) {
    while (*src) *dst++ = *src++;
    *dst = 0;
}

static int my_strcmp(const char *a, const char *b) {
    while (*a && *b) {
        if (*a != *b) return (unsigned char)*a - (unsigned char)*b;
        a++; b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

static int my_strncmp(const char *a, const char *b, int n) {
    for (int i = 0; i < n; ++i) {
        if (!*a || !*b) return 1; 
        if (*a != *b) return (unsigned char)*a - (unsigned char)*b;
        a++; b++;
    }
    return 0;
}

static int my_abs(int x) { return x < 0 ? -x : x; }

static int my_itoa(int val, char *buf, int max_len) {
    if (val == 0) {
        if (max_len > 1) { buf[0] = '0'; buf[1] = 0; return 1; }
        return 0;
    }
    char tmp[12];
    int n = 0;
    int neg = 0;
    if (val < 0) { neg = 1; val = -val; }
    
    while (val && n < 10) {
        tmp[n++] = (char)('0' + (val % 10));
        val /= 10;
    }
    
    int p = 0;
    if (neg && p < max_len - 1) buf[p++] = '-';
    while (n > 0 && p < max_len - 1) buf[p++] = tmp[--n];
    buf[p] = 0;
    return p;
}

static int parse_int_from_buf(const char *buf, int start, int *end_pos) {
    int i = start;
    while (buf[i] == ' ') i++;
    int val = 0;
    int neg = 0;
    if (buf[i] == '-') { neg = 1; i++; }
    while (buf[i] >= '0' && buf[i] <= '9') {
        val = val * 10 + (buf[i] - '0');
        i++;
    }
    *end_pos = i;
    return neg ? -val : val;
}

static void apply_color_from_buffer(as3_ctx_t *C, int is_outline) {
    if (C->selected < 0 || C->selected >= C->count) return;
    as3_obj_t *obj = &C->objects[C->selected];
    
    int pos = 0;
    int r, g, b;
    
    r = parse_int_from_buf(C->color_buf, pos, &pos);
    g = parse_int_from_buf(C->color_buf, pos, &pos);
    b = parse_int_from_buf(C->color_buf, pos, &pos);
    
    if (r < 0) r = 0; if (r > 255) r = 255;
    if (g < 0) g = 0; if (g > 255) g = 255;
    if (b < 0) b = 0; if (b > 255) b = 255;
    
    if (is_outline) {
        obj->cr = (u8)r; obj->cg = (u8)g; obj->cb = (u8)b;
    } else {
        obj->r = (u8)r; obj->g = (u8)g; obj->b = (u8)b;
    }
    
    C->color_input_active = 0;
    C->color_buf[0] = 0;
    C->color_cursor = 0;
}

static f32 sin_tab[91];
static f32 cos_tab[91];
static int math_inited = 0;

static void init_math() {
    if (math_inited) return;
    for (int i = 0; i <= 90; ++i) {
        f32 rad = (f32)i * 3.14159265f / 180.0f;
        
        f32 s = rad;
        f32 t = rad;
        for (int k = 1; k < 10; ++k) {
            t *= -rad * rad / ((2*k)*(2*k+1));
            s += t;
        }
        sin_tab[i] = s;
        
        t = 1.0f;
        f32 c = 1.0f;
        for (int k = 1; k < 10; ++k) {
            t *= -rad * rad / ((2*k-1)*(2*k));
            c += t;
        }
        cos_tab[i] = c;
    }
    math_inited = 1;
}

static f32 my_sin(f32 deg) {
    init_math();
    while (deg < 0) deg += 360;
    while (deg >= 360) deg -= 360;
    int d = (int)deg;
    if (d > 270) return -sin_tab[360 - d];
    if (d > 180) return -sin_tab[d - 180];
    if (d > 90)  return sin_tab[180 - d];
    return sin_tab[d];
}

static f32 my_cos(f32 deg) {
    init_math();
    while (deg < 0) deg += 360;
    while (deg >= 360) deg -= 360;
    int d = (int)deg;
    if (d > 270) return cos_tab[360 - d];
    if (d > 180) return -cos_tab[d - 180];
    if (d > 90)  return -cos_tab[180 - d];
    return cos_tab[d];
}

static f32 fast_inv_sqrt(f32 x) {
    if (x <= 0.0f) return 0.0f;
    f32 guess = x * 0.5f; 
    if (guess == 0.0f) guess = 0.0001f;
    for (int i = 0; i < 5; ++i) {
        guess = guess * (1.5f - 0.5f * x * guess * guess);
    }
    return guess;
}

typedef struct { f32 x, y, z; } vec3_t;

static vec3_t vsub(vec3_t a, vec3_t b) { return (vec3_t){a.x-b.x, a.y-b.y, a.z-b.z}; }
static vec3_t vcross(vec3_t a, vec3_t b) {
    return (vec3_t){a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x};
}
static f32 vdot(vec3_t a, vec3_t b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static void vnorm(vec3_t *v) {
    f32 len_sq = v->x*v->x + v->y*v->y + v->z*v->z;
    if (len_sq < 0.0001f) return;
    f32 inv = fast_inv_sqrt(len_sq);
    v->x *= inv; v->y *= inv; v->z *= inv;
}

static f32 g_cam_mx[3], g_cam_my[3], g_cam_mz[3];
static f32 g_cam_cx, g_cam_cy;
static f32 g_cam_scale;
static f32 g_cam_dist; 

static void setup_camera(as3_ctx_t *C, int vw, int vh) {
    g_cam_cx = vw / 2.0f;
    g_cam_cy = vh / 2.0f;
    g_cam_scale = (vw < vh ? vw : vh) * 0.8f;
    g_cam_dist = C->cam_dist;
    
    f32 cy = my_cos(C->cam_yaw);
    f32 sy = my_sin(C->cam_yaw);
    f32 cp = my_cos(C->cam_pitch);
    f32 sp = my_sin(C->cam_pitch);
    
    vec3_t fwd = {-sy * cp, -sp, -cy * cp};
    vec3_t right = {cy, 0, -sy};
    vec3_t up = vcross(right, fwd);
    vnorm(&up);
    
    g_cam_mx[0] = right.x; g_cam_mx[1] = right.y; g_cam_mx[2] = right.z;
    g_cam_my[0] = up.x;    g_cam_my[1] = up.y;    g_cam_my[2] = up.z;
    g_cam_mz[0] = fwd.x;   g_cam_mz[1] = fwd.y;   g_cam_mz[2] = fwd.z;
}

static int project_point(f32 wx, f32 wy, f32 wz, f32 *sx, f32 *sy, f32 *depth) {
    f32 vx = g_cam_mx[0]*wx + g_cam_mx[1]*wy + g_cam_mx[2]*wz;
    f32 vy = g_cam_my[0]*wx + g_cam_my[1]*wy + g_cam_my[2]*wz;
    f32 vz = g_cam_mz[0]*wx + g_cam_mz[1]*wy + g_cam_mz[2]*wz;
    
    f32 pz = vz + g_cam_dist; 
    
    if (pz <= 0.1f) return 0;
    
    f32 p_scale = g_cam_scale / pz;
    *sx = g_cam_cx + vx * p_scale;
    *sy = g_cam_cy - vy * p_scale; 
    *depth = pz;
    return 1;
}

static void transform_vertex(as3_obj_t *obj, f32 lx, f32 ly, f32 lz, f32 *ox, f32 *oy, f32 *oz) {
    while (obj->rx > 360.0f) obj->rx -= 360.0f;
    while (obj->rx < -360.0f) obj->rx += 360.0f;
    while (obj->ry > 360.0f) obj->ry -= 360.0f;
    while (obj->ry < -360.0f) obj->ry += 360.0f;
    while (obj->rz > 360.0f) obj->rz -= 360.0f;
    while (obj->rz < -360.0f) obj->rz += 360.0f;

    f32 sx = lx * obj->sx;
    f32 sy = ly * obj->sy;
    f32 sz = lz * obj->sz;
    
    f32 cy = my_cos(obj->rx);
    f32 sy_rot = my_sin(obj->rx);
    f32 ty = sy * cy - sz * sy_rot;
    f32 tz = sy * sy_rot + sz * cy;
    sy = ty; sz = tz;
    
    cy = my_cos(obj->ry);
    sy_rot = my_sin(obj->ry);
    f32 tx = sx * cy + sz * sy_rot;
    tz = -sx * sy_rot + sz * cy;
    sx = tx; sz = tz;
    
    cy = my_cos(obj->rz);
    sy_rot = my_sin(obj->rz);
    tx = sx * cy - sy * sy_rot;
    ty = sx * sy_rot + sy * cy;
    sx = tx; sy = ty;
    
    *ox = sx + obj->x;
    *oy = sy + obj->y;
    *oz = sz + obj->z;
}

typedef struct {
    f32 x, y;
    f32 depth;
    u8 r, g, b, a;
} poly_pt_t;

typedef struct {
    poly_pt_t pts[4];
    int npts;
    f32 avg_depth;
    u8 cr, cg, cb;
    u8 ca;
} face_t;

static face_t faces[512]; 
static int nfaces = 0;

static void add_face_poly(poly_pt_t *pts, int np, u8 r, u8 g, u8 b, u8 a, u8 cr, u8 cg, u8 cb, u8 ca) {
    if (nfaces >= 512) return;
    face_t *F = &faces[nfaces++];
    F->npts = np;
    F->avg_depth = 0;
    for (int i = 0; i < np && i < 4; ++i) {
        F->pts[i] = pts[i];
        F->avg_depth += pts[i].depth;
    }
    F->avg_depth /= np;
    F->cr = cr; F->cg = cg; F->cb = cb; F->ca = ca;
}

static void draw_cube_faces(as3_ctx_t *C, as3_obj_t *obj) {
    (void)C;
    f32 verts[8][3];
    f32 hs = 0.5f;
    verts[0][0]=-hs; verts[0][1]=-hs; verts[0][2]=-hs;
    verts[1][0]= hs; verts[1][1]=-hs; verts[1][2]=-hs;
    verts[2][0]= hs; verts[2][1]= hs; verts[2][2]=-hs;
    verts[3][0]=-hs; verts[3][1]= hs; verts[3][2]=-hs;
    verts[4][0]=-hs; verts[4][1]=-hs; verts[4][2]= hs;
    verts[5][0]= hs; verts[5][1]=-hs; verts[5][2]= hs;
    verts[6][0]= hs; verts[6][1]= hs; verts[6][2]= hs;
    verts[7][0]=-hs; verts[7][1]= hs; verts[7][2]= hs;
    
    f32 wverts[8][3];
    for (int i = 0; i < 8; ++i) {
        transform_vertex(obj, verts[i][0], verts[i][1], verts[i][2], 
                         &wverts[i][0], &wverts[i][1], &wverts[i][2]);
    }
    
    int face_indices[6][4] = {
        {0,1,2,3}, {5,4,7,6}, {4,0,3,7}, {1,5,6,2}, {3,2,6,7}, {4,5,1,0}
    };
    
    for (int f = 0; f < 6; ++f) {
        poly_pt_t pts[4];
        int valid = 1;
        for (int i = 0; i < 4; ++i) {
            int vi = face_indices[f][i];
            if (!project_point(wverts[vi][0], wverts[vi][1], wverts[vi][2], 
                               &pts[i].x, &pts[i].y, &pts[i].depth)) {
                valid = 0; break;
            }
            pts[i].r = obj->r; pts[i].g = obj->g; pts[i].b = obj->b; pts[i].a = obj->a_fill;
        }
        if (valid) {
            add_face_poly(pts, 4, obj->r, obj->g, obj->b, obj->a_fill, 
                          obj->cr, obj->cg, obj->cb, obj->a_cont);
        }
    }
}

static void draw_sphere_faces(as3_ctx_t *C, as3_obj_t *obj) {
    (void)C;
    const int LAT = 8;  
    const int LON = 12; 
    
    f32 radius = 0.5f;
    
    f32 verts[(LAT+1)*(LON+1)][3];
    int v_idx = 0;
    
    for (int lat = 0; lat <= LAT; ++lat) {
        f32 theta = (f32)lat * 3.14159265f / (f32)LAT; 
        f32 sin_theta = my_sin(theta * 180.0f / 3.14159265f);
        f32 cos_theta = my_cos(theta * 180.0f / 3.14159265f);
        
        for (int lon = 0; lon <= LON; ++lon) {
            f32 phi = (f32)lon * 2.0f * 3.14159265f / (f32)LON; 
            f32 sin_phi = my_sin(phi * 180.0f / 3.14159265f);
            f32 cos_phi = my_cos(phi * 180.0f / 3.14159265f);
            
            f32 x = radius * sin_theta * cos_phi;
            f32 y = radius * cos_theta;
            f32 z = radius * sin_theta * sin_phi;
            
            transform_vertex(obj, x, y, z, &verts[v_idx][0], &verts[v_idx][1], &verts[v_idx][2]);
            v_idx++;
        }
    }
    
    for (int lat = 0; lat < LAT; ++lat) {
        for (int lon = 0; lon < LON; ++lon) {
            int i0 = lat * (LON+1) + lon;
            int i1 = i0 + 1;
            int i2 = i0 + (LON+1);
            int i3 = i2 + 1;
            
            poly_pt_t pts[4];
            int valid = 1;
            
            if (!project_point(verts[i0][0], verts[i0][1], verts[i0][2], &pts[0].x, &pts[0].y, &pts[0].depth)) valid = 0;
            if (valid && !project_point(verts[i1][0], verts[i1][1], verts[i1][2], &pts[1].x, &pts[1].y, &pts[1].depth)) valid = 0;
            if (valid && !project_point(verts[i3][0], verts[i3][1], verts[i3][2], &pts[2].x, &pts[2].y, &pts[2].depth)) valid = 0;
            if (valid && !project_point(verts[i2][0], verts[i2][1], verts[i2][2], &pts[3].x, &pts[3].y, &pts[3].depth)) valid = 0;
            
            if (valid) {
                pts[0].r = obj->r; pts[0].g = obj->g; pts[0].b = obj->b; pts[0].a = obj->a_fill;
                pts[1].r = obj->r; pts[1].g = obj->g; pts[1].b = obj->b; pts[1].a = obj->a_fill;
                pts[2].r = obj->r; pts[2].g = obj->g; pts[2].b = obj->b; pts[2].a = obj->a_fill;
                pts[3].r = obj->r; pts[3].g = obj->g; pts[3].b = obj->b; pts[3].a = obj->a_fill;
                
                add_face_poly(pts, 4, obj->r, obj->g, obj->b, obj->a_fill, 
                              obj->cr, obj->cg, obj->cb, obj->a_cont);
            }
        }
    }
}

static void draw_cone_faces(as3_ctx_t *C, as3_obj_t *obj) {
    (void)C;
    f32 base_verts[4][3] = {
        {-0.5f, -0.5f, -0.5f},
        { 0.5f, -0.5f, -0.5f},
        { 0.5f, -0.5f,  0.5f},
        {-0.5f, -0.5f,  0.5f}
    };
    f32 apex_vert[3] = {0.0f, 0.5f, 0.0f};
    
    f32 wb[4][3], wa[3];
    for (int i = 0; i < 4; ++i) {
        transform_vertex(obj, base_verts[i][0], base_verts[i][1], base_verts[i][2], 
                         &wb[i][0], &wb[i][1], &wb[i][2]);
    }
    transform_vertex(obj, apex_vert[0], apex_vert[1], apex_vert[2], 
                     &wa[0], &wa[1], &wa[2]);
    
    for (int i = 0; i < 4; ++i) {
        int j = (i + 1) % 4;
        poly_pt_t pts[4];
        int valid = 1;
        
        if (!project_point(wb[i][0], wb[i][1], wb[i][2], &pts[0].x, &pts[0].y, &pts[0].depth)) valid = 0;
        if (valid && !project_point(wb[j][0], wb[j][1], wb[j][2], &pts[1].x, &pts[1].y, &pts[1].depth)) valid = 0;
        if (valid && !project_point(wa[0], wa[1], wa[2], &pts[2].x, &pts[2].y, &pts[2].depth)) valid = 0;
        pts[3] = pts[2];
        
        if (valid) {
            pts[0].r = obj->r; pts[0].g = obj->g; pts[0].b = obj->b; pts[0].a = obj->a_fill;
            pts[1].r = obj->r; pts[1].g = obj->g; pts[1].b = obj->b; pts[1].a = obj->a_fill;
            pts[2].r = obj->r; pts[2].g = obj->g; pts[2].b = obj->b; pts[2].a = obj->a_fill;
            pts[3].r = obj->r; pts[3].g = obj->g; pts[3].b = obj->b; pts[3].a = obj->a_fill;
            
            add_face_poly(pts, 3, obj->r, obj->g, obj->b, obj->a_fill, 
                          obj->cr, obj->cg, obj->cb, obj->a_cont);
        }
    }
    
    poly_pt_t bottom_pts[4];
    int valid_bottom = 1;
    for (int i = 0; i < 4; ++i) {
        if (!project_point(wb[i][0], wb[i][1], wb[i][2], 
                           &bottom_pts[i].x, &bottom_pts[i].y, &bottom_pts[i].depth)) {
            valid_bottom = 0; break;
        }
        bottom_pts[i].r = obj->r; bottom_pts[i].g = obj->g; bottom_pts[i].b = obj->b; bottom_pts[i].a = obj->a_fill;
    }
    if (valid_bottom) {
        add_face_poly(bottom_pts, 4, obj->r, obj->g, obj->b, obj->a_fill, 
                      obj->cr, obj->cg, obj->cb, obj->a_cont);
    }
}

static void flush_faces(gui_gfx_t *g, int ox, int oy, int ow, int oh) {
    for (int i = 0; i < nfaces - 1; ++i) {
        for (int j = 0; j < nfaces - i - 1; ++j) {
            if (faces[j].avg_depth < faces[j+1].avg_depth) {
                face_t tmp = faces[j];
                faces[j] = faces[j+1];
                faces[j+1] = tmp;
            }
        }
    }
    
    for (int i = 0; i < nfaces; ++i) {
        face_t *F = &faces[i];
        if (F->npts < 3) continue;
        
        f32 min_y = F->pts[0].y, max_y = F->pts[0].y;
        for (int k = 1; k < F->npts; ++k) {
            if (F->pts[k].y < min_y) min_y = F->pts[k].y;
            if (F->pts[k].y > max_y) max_y = F->pts[k].y;
        }
        
        int iy_min = (int)min_y;
        int iy_max = (int)max_y;
        if (iy_min < oy) iy_min = oy;
        if (iy_max >= oy + oh) iy_max = oy + oh - 1;
        
        for (int y = iy_min; y <= iy_max; ++y) {
            f32 fy = (f32)y + 0.5f;
            f32 xs[4];
            int nx = 0;
            
            for (int k = 0; k < F->npts; ++k) {
                int k2 = (k + 1) % F->npts;
                f32 y1 = F->pts[k].y, y2 = F->pts[k2].y;
                f32 x1 = F->pts[k].x, x2 = F->pts[k2].x;
                
                if ((y1 <= fy && y2 > fy) || (y2 <= fy && y1 > fy)) {
                    f32 t = (fy - y1) / (y2 - y1);
                    xs[nx++] = x1 + t * (x2 - x1);
                }
            }
            
            if (nx >= 2) {
                for(int a=0;a<nx-1;++a)for(int b=a+1;b<nx;++b)if(xs[a]>xs[b]){f32 tmp=xs[a];xs[a]=xs[b];xs[b]=tmp;}
                
                int ix0 = (int)xs[0];
                int ix1 = (int)xs[nx-1];
                if (ix0 < ox) ix0 = ox;
                if (ix1 >= ox + ow) ix1 = ox + ow - 1;
                
                if (ix1 >= ix0) {
                    if (F->pts[0].a > 128) { 
                        g->rect(ix0, y, ix1 - ix0 + 1, 1, F->pts[0].r, F->pts[0].g, F->pts[0].b);
                    } else if (F->pts[0].a > 0) {
                        g->rect(ix0, y, ix1 - ix0 + 1, 1, F->pts[0].r/2, F->pts[0].g/2, F->pts[0].b/2);
                    }
                    
                    if (F->ca > 0) {
                         g->rect(ix0, y, 1, 1, F->cr, F->cg, F->cb);
                         g->rect(ix1, y, 1, 1, F->cr, F->cg, F->cb);
                    }
                }
            }
        }
    }
    nfaces = 0;
}

static void draw_grid_floor(gui_gfx_t *g, int ox, int oy, int ow, int oh) {
    const int GRID_SIZE = 10; 
    const float STEP = 1.0f;  
    u8 line_r = 200, line_g = 200, line_b = 200; 
    u8 axis_r = 100, axis_g = 100, axis_b = 100; 
    
    for (int i = -GRID_SIZE; i <= GRID_SIZE; ++i) {
        f32 x_pos = (f32)i * STEP;
        f32 z_start = -(f32)(GRID_SIZE + 1) * STEP;
        f32 z_end = (f32)(GRID_SIZE + 1) * STEP;
        
        f32 sx1, sy1, d1, sx2, sy2, d2;
        if (!project_point(x_pos, 0.0f, z_start, &sx1, &sy1, &d1)) continue;
        if (!project_point(x_pos, 0.0f, z_end, &sx2, &sy2, &d2)) continue;
        
        u8 r = (i == 0) ? axis_r : line_r;
        u8 gr = (i == 0) ? axis_g : line_g;
        u8 b = (i == 0) ? axis_b : line_b;
        
        int ix1=(int)sx1, iy1=(int)sy1, ix2=(int)sx2, iy2=(int)sy2;
        int dx = my_abs(ix2-ix1), dy = my_abs(iy2-iy1);
        int step_x = ix1<ix2?1:-1, step_y=iy1<iy2?1:-1;
        int err = dx-dy;
        while(1) {
            if(ix1>=ox&&ix1<ox+ow&&iy1>=oy&&iy1<oy+oh) 
                g->rect(ix1,iy1,1,1,r,gr,b);
            if(ix1==ix2&&iy1==iy2) break;
            int e2=2*err;
            if(e2>-dy){err-=dy;ix1+=step_x;}
            if(e2<dx){err+=dx;iy1+=step_y;}
        }
    }
    
    for (int i = -GRID_SIZE; i <= GRID_SIZE; ++i) {
        f32 z_pos = (f32)i * STEP;
        f32 x_start = -(f32)(GRID_SIZE + 1) * STEP;
        f32 x_end = (f32)(GRID_SIZE + 1) * STEP;
        
        f32 sx1, sy1, d1, sx2, sy2, d2;
        if (!project_point(x_start, 0.0f, z_pos, &sx1, &sy1, &d1)) continue;
        if (!project_point(x_end, 0.0f, z_pos, &sx2, &sy2, &d2)) continue;
        
        u8 r = (i == 0) ? axis_r : line_r;
        u8 gr = (i == 0) ? axis_g : line_g;
        u8 b = (i == 0) ? axis_b : line_b;
        
        int ix1=(int)sx1, iy1=(int)sy1, ix2=(int)sx2, iy2=(int)sy2;
        int dx = my_abs(ix2-ix1), dy = my_abs(iy2-iy1);
        int step_x = ix1<ix2?1:-1, step_y=iy1<iy2?1:-1;
        int err = dx-dy;
        while(1) {
            if(ix1>=ox&&ix1<ox+ow&&iy1>=oy&&iy1<oy+oh) 
                g->rect(ix1,iy1,1,1,r,gr,b);
            if(ix1==ix2&&iy1==iy2) break;
            int e2=2*err;
            if(e2>-dy){err-=dy;ix1+=step_x;}
            if(e2<dx){err+=dx;iy1+=step_y;}
        }
    }
}

static f32 g_gizmo_tip_x_sx, g_gizmo_tip_x_sy;
static f32 g_gizmo_tip_y_sx, g_gizmo_tip_y_sy;
static f32 g_gizmo_tip_z_sx, g_gizmo_tip_z_sy;
static int g_hover_axis = -1; 

static void draw_gizmos(as3_ctx_t *C, gui_gfx_t *gfx_ptr, int ox, int oy, int ow, int oh, int mx, int my) {
    g_hover_axis = -1; 
    
    if (C->selected < 0 || C->selected >= C->count) return;
    as3_obj_t *obj = &C->objects[C->selected];
    
    f32 gx, gy, gz;
    transform_vertex(obj, 0, 0, 0, &gx, &gy, &gz);
    
    f32 len = 1.5f;
    f32 ex = gx + len, ey = gy, ez = gz; 
    f32 ux = gx, uy = gy + len, uz = gz; 
    f32 fx = gx, fy = gy, fz = gz + len; 
    
    f32 sx0, sy0, d0;
    
    int proj_x_ok = project_point(ex, ey, ez, &g_gizmo_tip_x_sx, &g_gizmo_tip_x_sy, &d0);
    int proj_y_ok = project_point(ux, uy, uz, &g_gizmo_tip_y_sx, &g_gizmo_tip_y_sy, &d0);
    int proj_z_ok = project_point(fx, fy, fz, &g_gizmo_tip_z_sx, &g_gizmo_tip_z_sy, &d0);
    
    if (proj_x_ok) {
        f32 dx = mx - g_gizmo_tip_x_sx;
        f32 dy = my - g_gizmo_tip_x_sy;
        if (dx*dx + dy*dy < 100.0f) g_hover_axis = 0; 
    }
    if (proj_y_ok) {
        f32 dx = mx - g_gizmo_tip_y_sx;
        f32 dy = my - g_gizmo_tip_y_sy;
        if (dx*dx + dy*dy < 100.0f) g_hover_axis = 1;
    }
    if (proj_z_ok) {
        f32 dx = mx - g_gizmo_tip_z_sx;
        f32 dy = my - g_gizmo_tip_z_sy;
        if (dx*dx + dy*dy < 100.0f) g_hover_axis = 2;
    }
    
    #define SAFE_DRAW_LINE(x1,y1,x2,y2,r_c,g_c,b_c, thick) do { \
        int ix1=(int)x1, iy1=(int)y1, ix2=(int)x2, iy2=(int)y2; \
        int dx = my_abs(ix2-ix1), dy = my_abs(iy2-iy1); \
        int step_x = ix1<ix2?1:-1, step_y=iy1<iy2?1:-1; \
        int err = dx-dy; \
        int cx=ix1,cy=iy1; \
        while(1) { \
            if(cx>=ox&&cx<ox+ow&&cy>=oy&&cy<oy+oh) gfx_ptr->rect(cx-thick/2,cy-thick/2,thick,thick,r_c,g_c,b_c); \
            if(cx==ix2&&cy==iy2)break; \
            int e2=2*err; \
            if(e2>-dy){err-=dy;cx+=step_x;} \
            if(e2<dx){err+=dx;cy+=step_y;} \
        } \
    } while(0)

    if (project_point(gx, gy, gz, &sx0, &sy0, &d0) && proj_x_ok) {
        int cur_th = (g_hover_axis == 0) ? 5 : 2;
        SAFE_DRAW_LINE(sx0, sy0, g_gizmo_tip_x_sx, g_gizmo_tip_x_sy, 255, 50, 50, cur_th);
    }
    if (project_point(gx, gy, gz, &sx0, &sy0, &d0) && proj_y_ok) {
        int cur_th = (g_hover_axis == 1) ? 5 : 2;
        SAFE_DRAW_LINE(sx0, sy0, g_gizmo_tip_y_sx, g_gizmo_tip_y_sy, 50, 255, 50, cur_th);
    }
    if (project_point(gx, gy, gz, &sx0, &sy0, &d0) && proj_z_ok) {
        int cur_th = (g_hover_axis == 2) ? 5 : 2;
        SAFE_DRAW_LINE(sx0, sy0, g_gizmo_tip_z_sx, g_gizmo_tip_z_sy, 50, 50, 255, cur_th);
    }
    
    #undef SAFE_DRAW_LINE
}

static int hit_test_object(as3_ctx_t *C, int mx, int my) {
    int best_hit = -1;
    f32 best_depth = 1e9f;
    
    for (int i = 0; i < C->count; ++i) {
        as3_obj_t *obj = &C->objects[i];
        f32 wx, wy, wz;
        transform_vertex(obj, 0, 0, 0, &wx, &wy, &wz); 
        
        f32 sx, sy, depth;
        if (!project_point(wx, wy, wz, &sx, &sy, &depth)) continue;
        
        f32 radius_px = obj->sx * g_cam_scale / depth; 
        if (radius_px < 10.0f) radius_px = 10.0f; 
        
        f32 dx = sx - (f32)mx;
        f32 dy = sy - (f32)my;
        
        if (dx*dx + dy*dy < radius_px * radius_px) {
            if (depth < best_depth) {
                best_depth = depth;
                best_hit = i;
            }
        }
    }
    return best_hit;
}

void as3_draw(as3_ctx_t *C, gui_gfx_t *g, int cx, int cy, int cw, int ch) {
    g->rect(cx, cy, cw, ch, 255, 255, 255);
    
    int sidebar_w = cw * 30 / 100;
    if (sidebar_w < 150) sidebar_w = 150;
    int vp_w = cw - sidebar_w;
    int vp_h = ch;
    
    C->vp_w = vp_w;
    C->vp_h = vp_h;
    C->sb_x = cx + vp_w;
    C->sb_y = cy;
    C->sb_w = sidebar_w;
    C->sb_h = ch;
    
    setup_camera(C, vp_w, vp_h);
    
    draw_grid_floor(g, cx, cy, vp_w, vp_h);
    
    nfaces = 0;
    for (int i = 0; i < C->count; ++i) {
        if (C->objects[i].type == AS3_TYPE_CUBE) {
            draw_cube_faces(C, &C->objects[i]);
        } else if (C->objects[i].type == AS3_TYPE_SPHERE) {
            draw_sphere_faces(C, &C->objects[i]);
        } else if (C->objects[i].type == AS3_TYPE_CONE) {
            draw_cone_faces(C, &C->objects[i]);
        }
    }
    
    flush_faces(g, cx, cy, vp_w, vp_h);
    
    draw_gizmos(C, g, cx, cy, vp_w, vp_h, C->mouse_x_prev, C->mouse_y_prev);
    
    g->rect(C->sb_x - 1, cy, 1, ch, 0, 0, 0);
    g->rect(C->sb_x, C->sb_y, C->sb_w, C->sb_h, 240, 240, 240);
    
    g->rect(C->sb_x, C->sb_y + 30, C->sb_w, 1, 0, 0, 0);
    g->str("TOOLBOX", C->sb_x + 10, C->sb_y + 10, 0, 0, 0); 
    
    int btn_y = C->sb_y + 40;
    g->rect(C->sb_x + 10, btn_y, C->sb_w - 20, 25, 220, 220, 220);
    g->rect(C->sb_x + 10, btn_y, C->sb_w - 20, 1, 0, 0, 0); 
    g->rect(C->sb_x + 10, btn_y + 24, C->sb_w - 20, 1, 0, 0, 0); 
    g->str("+ CUBE", C->sb_x + 15, btn_y + 5, 0, 0, 0);
    
    btn_y += 30;
    g->rect(C->sb_x + 10, btn_y, C->sb_w - 20, 25, 220, 220, 220);
    g->rect(C->sb_x + 10, btn_y, C->sb_w - 20, 1, 0, 0, 0);
    g->rect(C->sb_x + 10, btn_y + 24, C->sb_w - 20, 1, 0, 0, 0);
    g->str("+ SPHERE", C->sb_x + 15, btn_y + 5, 0, 0, 0);
    
    btn_y += 30;
    g->rect(C->sb_x + 10, btn_y, C->sb_w - 20, 25, 220, 220, 220);
    g->rect(C->sb_x + 10, btn_y, C->sb_w - 20, 1, 0, 0, 0);
    g->rect(C->sb_x + 10, btn_y + 24, C->sb_w - 20, 1, 0, 0, 0);
    g->str("+ CONE", C->sb_x + 15, btn_y + 5, 0, 0, 0); 
    
    btn_y += 30;
    g->rect(C->sb_x + 10, btn_y, C->sb_w - 20, 25, 220, 220, 220);
    g->rect(C->sb_x + 10, btn_y, C->sb_w - 20, 1, 0, 0, 0);
    g->rect(C->sb_x + 10, btn_y + 24, C->sb_w - 20, 1, 0, 0, 0);
    g->str("- DELETE", C->sb_x + 15, btn_y + 5, 0, 0, 0);
    
    btn_y += 35;
    
    const char *mode_str = "MODE: MOVE"; 
    if (C->mode == AS3_MODE_MOVE) {
        mode_str = "MODE: MOVE";
    } else if (C->mode == AS3_MODE_SCALE) {
        mode_str = "MODE: SCALE";
    } else {
        mode_str = "MODE: ERROR"; 
        C->mode = AS3_MODE_MOVE; 
    }
    
    g->str(mode_str, C->sb_x + 10, btn_y, 0, 0, 0);
    
    const char *axis_str = "AXIS: X";
    if (C->active_axis == 0) axis_str = "AXIS: X";
    else if (C->active_axis == 1) axis_str = "AXIS: Y";
    else if (C->active_axis == 2) axis_str = "AXIS: Z";
    g->str(axis_str, C->sb_x + 10, btn_y + 15, 0, 0, 0);
    
    g->str("TAB:Switch LKM:Drag", C->sb_x + 10, btn_y + 30, 80, 80, 80);
    g->str("WASD:Cam C/O:Color", C->sb_x + 10, btn_y + 45, 80, 80, 80);
    
    int outliner_y = btn_y + 70;
    g->rect(C->sb_x, outliner_y, C->sb_w, 1, 0, 0, 0);
    g->str("OUTLINER", C->sb_x + 10, outliner_y + 5, 0, 0, 0);
    
    int item_h = 18;
    int items_visible = (C->sb_h - (outliner_y - C->sb_y) - 10) / item_h;
    if (items_visible < 1) items_visible = 1;
    
    for (int i = 0; i < C->count && i < items_visible; ++i) {
        int iy = outliner_y + 25 + i * item_h;
        if (iy + item_h > C->sb_y + C->sb_h) break;
        
        int is_sel = (C->selected == i);
        if (is_sel) {
            g->rect(C->sb_x + 5, iy, C->sb_w - 10, item_h, 180, 220, 255); 
        } else {
            g->rect(C->sb_x + 5, iy, C->sb_w - 10, item_h, 230, 230, 230);
        }
        
        char label[32];
        int lp = 0;
        if (C->objects[i].type == AS3_TYPE_CUBE) { label[lp++]='C'; label[lp++]='U'; label[lp++]='B'; }
        else if (C->objects[i].type == AS3_TYPE_SPHERE) { label[lp++]='S'; label[lp++]='P'; }
        else { label[lp++]='C'; label[lp++]='N'; }
        label[lp++]='_';
        lp += my_itoa(i, label+lp, 10);
        label[lp]=0;
        
        g->str(label, C->sb_x + 10, iy + 2, 0, 0, 0);
    }
    
    int prop_sep_y = C->sb_y + C->sb_h - 100;
    if (prop_sep_y < outliner_y + 50) prop_sep_y = outliner_y + 50;
    
    g->rect(C->sb_x, prop_sep_y, C->sb_w, 1, 0, 0, 0);
    g->str("PROPERTIES", C->sb_x + 10, prop_sep_y + 5, 0, 0, 0);
    
    if (C->selected >= 0 && C->selected < C->count) {
        as3_obj_t *obj = &C->objects[C->selected];
        char buf[64];
        
        buf[0]='P'; buf[1]=':';
        int p=2;
        p += my_itoa((int)obj->x, buf+p, 10); buf[p++]=' ';
        p += my_itoa((int)obj->y, buf+p, 10); buf[p++]=' ';
        p += my_itoa((int)obj->z, buf+p, 10);
        buf[p++]=0;
        g->str(buf, C->sb_x + 10, prop_sep_y + 20, 0, 0, 0);
        
        buf[0]='S'; buf[1]=':'; p=2;
        p += my_itoa((int)(obj->sx*10), buf+p, 10); buf[p++]=' ';
        p += my_itoa((int)(obj->sy*10), buf+p, 10); buf[p++]=' ';
        p += my_itoa((int)(obj->sz*10), buf+p, 10);
        buf[p++]=0;
        g->str(buf, C->sb_x + 10, prop_sep_y + 35, 0, 0, 0);
        
        g->rect(C->sb_x + 10, prop_sep_y + 50, 15, 15, obj->r, obj->g, obj->b);
        g->str("FILL", C->sb_x + 30, prop_sep_y + 52, 0, 0, 0);
        
        g->rect(C->sb_x + 10, prop_sep_y + 70, 15, 15, obj->cr, obj->cg, obj->cb);
        g->str("LINE", C->sb_x + 30, prop_sep_y + 72, 0, 0, 0);
        
    } else {
        g->str("NO SELECTION", C->sb_x + 10, prop_sep_y + 30, 100, 100, 100);
    }
    
    if (C->color_input_active) {
        int input_y = cy + ch - 40;
        g->rect(cx, input_y, vp_w, 30, 255, 255, 200); 
        g->rect(cx, input_y, vp_w, 1, 0, 0, 0);
        g->rect(cx, input_y + 29, vp_w, 1, 0, 0, 0);
        
        const char *prompt = (C->color_input_active == 1) ? "SET FILL COLOR (R G B): " : "SET LINE COLOR (R G B): ";
        g->str(prompt, cx + 10, input_y + 8, 0, 0, 0);
        
        int prompt_len = my_strlen(prompt) * 8; 
        g->str(C->color_buf, cx + 10 + prompt_len, input_y + 8, 0, 0, 0);
        
        static int blink_cnt = 0;
        blink_cnt++;
        if ((blink_cnt % 30) < 15) {
             g->ch('_', cx + 10 + prompt_len + (my_strlen(C->color_buf)*8), input_y + 8, 0, 0, 0);
        }
    }
}

int as3_click(as3_ctx_t *C, int mx, int my) {
    C->mouse_x_prev = mx;
    C->mouse_y_prev = my;

    int local_sb_x = C->vp_w; 
    int local_sb_y = 0;
    
    if (mx >= local_sb_x && mx < local_sb_x + C->sb_w && my >= local_sb_y && my < local_sb_y + C->sb_h) {
        int btn_y = 40; 
        
        if (my >= btn_y && my < btn_y + 25) {
            if (C->count < AS3_MAX_OBJECTS) {
                as3_obj_t *o = &C->objects[C->count++];
                o->type = AS3_TYPE_CUBE;
                o->x = 0; o->y = 0; o->z = 0;
                o->sx = 1; o->sy = 1; o->sz = 1;
                o->rx = 0; o->ry = 0; o->rz = 0;
                o->r = 255; o->g = 0; o->b = 0; o->a_fill = 255;
                o->cr = 0; o->cg = 0; o->cb = 0; o->a_cont = 255;
                C->selected = C->count - 1;
            }
            return 1;
        }
        btn_y += 30;
        if (my >= btn_y && my < btn_y + 25) {
             if (C->count < AS3_MAX_OBJECTS) {
                as3_obj_t *o = &C->objects[C->count++];
                o->type = AS3_TYPE_SPHERE; 
                o->x = 0; o->y = 0; o->z = 0;
                o->sx = 1; o->sy = 1; o->sz = 1;
                o->rx = 0; o->ry = 0; o->rz = 0;
                o->r = 0; o->g = 255; o->b = 0; o->a_fill = 255;
                o->cr = 0; o->cg = 0; o->cb = 0; o->a_cont = 255;
                C->selected = C->count - 1;
            }
            return 1;
        }
        btn_y += 30;
        if (my >= btn_y && my < btn_y + 25) {
             if (C->count < AS3_MAX_OBJECTS) {
                as3_obj_t *o = &C->objects[C->count++];
                o->type = AS3_TYPE_CONE; 
                o->x = 0; o->y = 0; o->z = 0;
                o->sx = 1; o->sy = 1; o->sz = 1;
                o->rx = 0; o->ry = 0; o->rz = 0;
                o->r = 0; o->g = 0; o->b = 255; o->a_fill = 255; 
                o->cr = 0; o->cg = 0; o->cb = 0; o->a_cont = 255;
                C->selected = C->count - 1;
            }
            return 1;
        }
        btn_y += 30;
        if (my >= btn_y && my < btn_y + 25) {
            if (C->selected >= 0 && C->selected < C->count) {
                for (int i = C->selected; i < C->count - 1; ++i) {
                    C->objects[i] = C->objects[i+1];
                }
                C->count--;
                C->selected = -1;
            }
            return 1;
        }
        
        int outliner_start_local_y = btn_y + 35 + 70; 
        
        if (my >= outliner_start_local_y && my < outliner_start_local_y + 200) {
             int rel_y = my - outliner_start_local_y - 25; 
             if (rel_y >= 0) {
                 int item_idx = rel_y / 18; 
                 if (item_idx >= 0 && item_idx < C->count) {
                     C->selected = item_idx;
                     return 1;
                 }
             }
        }
        
        return 1; 
    }
    
    if (mx >= 0 && mx < C->vp_w && my >= 0 && my < C->vp_h) {
        if (g_hover_axis >= 0 && C->selected >= 0) {
            C->dragging = 1;
            C->drag_axis = g_hover_axis;
            C->mouse_x_prev = mx;
            C->mouse_y_prev = my;
            return 1;
        }
        
        int hit = hit_test_object(C, mx, my);
        if (hit >= 0) {
            C->selected = hit;
            C->dragging = 1;
            C->drag_axis = 1; 
            C->mouse_x_prev = mx;
            C->mouse_y_prev = my;
            return 1;
        } else {
            C->selected = -1;
        }
    }
    return 0;
}

int as3_release(as3_ctx_t *C) {
    C->dragging = 0;
    return 1;
}

int as3_key(as3_ctx_t *C, int key, int ctrl, int shift) {
    if (key == KEY_ESC) {
        if (C->color_input_active) {
            C->color_input_active = 0; 
            return 0;
        }
        return 1;
    }
    
    if (C->color_input_active) {
        if (key == KEY_ENTER) {
            apply_color_from_buffer(C, C->color_input_active == 2);
            return 0;
        }
        if (key == KEY_BACKSPACE) {
            if (C->color_cursor > 0) {
                C->color_buf[--C->color_cursor] = 0;
            }
            return 0;
        }
        if (key >= 32 && key <= 126) {
            if (C->color_cursor < 15) { 
                C->color_buf[C->color_cursor++] = (char)key;
                C->color_buf[C->color_cursor] = 0;
            }
            return 0;
        }
        return 0; 
    }

    
    if (key == 'c' || key == 'C') {
        C->color_input_active = 1; 
        C->color_buf[0] = 0;
        C->color_cursor = 0;
        if (C->selected >= 0 && C->selected < C->count) {
            as3_obj_t *o = &C->objects[C->selected];
            int p = 0;
            p += my_itoa(o->r, C->color_buf+p, 4); C->color_buf[p++]=' ';
            p += my_itoa(o->g, C->color_buf+p, 4); C->color_buf[p++]=' ';
            p += my_itoa(o->b, C->color_buf+p, 4);
            C->color_buf[p]=0;
            C->color_cursor = p;
        }
        return 0;
    }
    if (key == 'o' || key == 'O') {
        C->color_input_active = 2; 
        C->color_buf[0] = 0;
        C->color_cursor = 0;
         if (C->selected >= 0 && C->selected < C->count) {
            as3_obj_t *o = &C->objects[C->selected];
            int p = 0;
            p += my_itoa(o->cr, C->color_buf+p, 4); C->color_buf[p++]=' ';
            p += my_itoa(o->cg, C->color_buf+p, 4); C->color_buf[p++]=' ';
            p += my_itoa(o->cb, C->color_buf+p, 4);
            C->color_buf[p]=0;
            C->color_cursor = p;
        }
        return 0;
    }

    if (key == '\t') {
        C->mode = (C->mode == AS3_MODE_MOVE) ? AS3_MODE_SCALE : AS3_MODE_MOVE;
        return 0;
    }

    if (key == 'x' || key == 'X') { C->active_axis = 0; return 0; }
    if (key == 'y' || key == 'Y') { C->active_axis = 1; return 0; }
    if (key == 'z' || key == 'Z') { C->active_axis = 2; return 0; }

    if (C->selected >= 0 && C->selected < C->count) {
        as3_obj_t *o = &C->objects[C->selected];
        
        f32 step_move = shift ? 0.1f : 1.0f;
        f32 step_scale = shift ? 0.01f : 0.1f;

        if (C->mode == AS3_MODE_MOVE) {
            if (key == KEY_LEFT) {
                if (C->active_axis == 0) o->x -= step_move;
                else if (C->active_axis == 2) o->z -= step_move;
            }
            if (key == KEY_RIGHT) {
                if (C->active_axis == 0) o->x += step_move;
                else if (C->active_axis == 2) o->z += step_move;
            }
            if (key == KEY_UP) {
                if (C->active_axis == 1) o->y += step_move;
            }
            if (key == KEY_DOWN) {
                if (C->active_axis == 1) o->y -= step_move;
            }
            return 0; 
        } 
        else if (C->mode == AS3_MODE_SCALE) {
             if (key == KEY_LEFT) {
                if (C->active_axis == 0) o->sx -= step_scale;
                else if (C->active_axis == 2) o->sz -= step_scale;
            }
            if (key == KEY_RIGHT) {
                if (C->active_axis == 0) o->sx += step_scale;
                else if (C->active_axis == 2) o->sz += step_scale;
            }
            if (key == KEY_UP) {
                if (C->active_axis == 1) o->sy += step_scale;
            }
            if (key == KEY_DOWN) {
                if (C->active_axis == 1) o->sy -= step_scale;
            }
             if (o->sx < 0.1f) o->sx = 0.1f;
             if (o->sy < 0.1f) o->sy = 0.1f;
             if (o->sz < 0.1f) o->sz = 0.1f;
             return 0; 
        } 
    }
    
    switch(key) {
        case 'w': case 'W': C->cam_dist -= 0.5f; if(C->cam_dist < 2.0f) C->cam_dist = 2.0f; break;
        case 's': case 'S': C->cam_dist += 0.5f; if(C->cam_dist > 20.0f) C->cam_dist = 20.0f; break;
        case 'a': case 'A': C->cam_yaw -= 2.0f; break;
        case 'd': case 'D': C->cam_yaw += 2.0f; break;
        case 'e': case 'E': C->cam_pitch += 1.0f; if(C->cam_pitch > 85.0f) C->cam_pitch = 85.0f; break;
        case 'q': case 'Q': C->cam_pitch -= 1.0f; if(C->cam_pitch < -85.0f) C->cam_pitch = -85.0f; break;
    }
    
    return 0;
}

void as3_init(as3_ctx_t *C) {
    C->count = 0;
    C->selected = -1;
    C->cam_yaw = 45.0f;
    C->cam_pitch = 30.0f;
    C->cam_dist = 10.0f;
    C->mode = AS3_MODE_MOVE; 
    C->dragging = 0;
    C->active_axis = 0; 
    C->color_input_active = 0;
    C->color_buf[0] = 0;
    C->color_cursor = 0;
    C->outliner_scroll = 0;
    C->mouse_x_prev = 0;
    C->mouse_y_prev = 0;

    init_math();
    
    if (C->count < AS3_MAX_OBJECTS) {
        as3_obj_t *o = &C->objects[C->count++];
        o->type = AS3_TYPE_CUBE;
        o->x = 0; o->y = 0; o->z = 0;
        o->sx = 1; o->sy = 1; o->sz = 1;
        o->rx = 0; o->ry = 0; o->rz = 0;
        o->r = 255; o->g = 0; o->b = 0; o->a_fill = 255;
        o->cr = 0; o->cg = 0; o->cb = 0; o->a_cont = 255;
        C->selected = 0; 
    }
}

void as3_tick(as3_ctx_t *C) {
    (void)C;
}
