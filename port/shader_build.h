#ifndef ATHENA_SHADER_BUILD_H
#define ATHENA_SHADER_BUILD_H
/* --build-shaders: the programs' shaders into the shader cache, and once none is missing there, into the driver's. 0 when
 * done, ATHENA_SHADERS_AGAIN to be run once more. */
#define ATHENA_SHADERS_AGAIN 3
int athena_build_shaders(const char* elf_dir);
/* At a program's start, before its window: that in a process of its own, if it has not been done for this executable and
 * driver. ATHENA_SHADER_BUILD=0: not. */
void athena_shaders_ready(void);
#endif
