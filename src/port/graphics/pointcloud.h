/* Fork-only: pointcloud.c. */
#ifndef SDL_PORT_POINTCLOUD_H
#define SDL_PORT_POINTCLOUD_H

#ifdef __cplusplus
extern "C" {
#endif

/* --point-cloud: build the ship3d models from GAMEDAT's sprites at start-up
 * (pointcloud.c). */
#define SDL_POINT_CLOUD_SHIPS 1
#define SDL_POINT_CLOUD_ROCKS 2
int SdlPointCloudPrepare(const char *directory);
void SdlPointCloudWait(void);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_POINTCLOUD_H */
