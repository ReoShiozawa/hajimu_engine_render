#include "eng_internal.h"
#include <stdio.h>
/* Uses a 1x1 in-memory texture. No external file or user input. */
int main(void) {
    ENG_Renderer *r = eng_create("Sprite queue regression", 64, 64);
    if (!r) return 1;
    GLuint tex;
    const unsigned char red[] = {255, 0, 0, 255};
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, red);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    r->textures[0].gl_id = tex; r->textures[0].used = true; r->tex_count++;
    eng_clear(r, 0, 0, 0, 1);
    eng_draw_sprite(r, 1, 0, 0, 64, 64);
    eng_free_texture(r, 1);
    eng_batch_flush(r);  /* Read the backbuffer before swapping it. */
    unsigned char rgba[4] = {0};
    glReadPixels(r->drawable_w/2,r->drawable_h/2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    int ok = rgba[0] >= 250 && rgba[1] <= 5 && rgba[2] <= 5;
    fprintf(stderr, "center pixel: %u,%u,%u\n",rgba[0],rgba[1],rgba[2]);
    eng_destroy(r);
    return !ok;
}
