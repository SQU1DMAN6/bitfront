#ifndef BF_CHARACTER_H
#define BF_CHARACTER_H

#include "camera.h"
#include "movement.h"

enum
{
    LEFT_GLOVE = RIG_BODY_COUNT,
    RIGHT_GLOVE,
    CHARACTER_BONES
};

typedef struct
{
    Mat4 bone[CHARACTER_BONES], prop;
    Vec3 contact[3];
    float grip_error[2];
    bool first_person;
} CharacterPose;

bool character_meshes (Scene *scene);
Material character_material (MeshKind kind);
CharacterPose character_pose (const Rig *previous,
                              const Player *player,
                              float alpha,
                              CameraView camera,
                              bool first_person,
                              const CollisionWorld *world);
void character_bind (Vec3 joint[CHARACTER_BONES]);

#endif
