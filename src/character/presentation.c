#include "../../include/character.h"

#include <math.h>

typedef struct
{
    Vec3 joint;
    Quat orientation;
} JointPose;

static Mat4 transform (
    JointPose joint
)
{
    return mat_mul(mat_translate(joint.joint),
                   quat_matrix(joint.orientation));
}

static Vec3 offset (
    JointPose joint, Vec3 local
)
{
    return vadd(joint.joint,
                quat_rotate(joint.orientation, local));
}

static void place_arm (
    JointPose *upper, JointPose *lower, JointPose *hand
)
{
    const float upper_length = .288f, lower_length = .247f;
    Vec3 line = vsub(hand->joint, upper->joint);
    float reach = vlength(line);
    Vec3 along =
        reach > .001f
            ? vscale(line, 1 / reach)
            : quat_rotate(upper->orientation, V3(0, -1, 0));
    float distance = clampf(
        reach, .085f, upper_length + lower_length - .002f
    );
    float run = (upper_length * upper_length -
                 lower_length * lower_length +
                 distance * distance) /
                (2 * distance);
    float rise = sqrtf(
        fmaxf(0, upper_length * upper_length - run * run)
    );
    Vec3 follow = vsub(lower->joint, upper->joint);
    Vec3 pole =
        vsub(follow, vscale(along, vdot(along, follow)));
    if (vlength(pole) < .003f)
    {
        pole = vcross(along,
                      fabsf(along.z) < .8f ? V3(0, 0, 1)
                                           : V3(1, 0, 0));
    }
    Vec3 elbow = vadd(upper->joint,
                      vadd(vscale(along, run),
                           vscale(vnormal(pole), rise)));
    Vec3 wrist =
        vadd(upper->joint, vscale(along, distance));
    Vec3 down = V3(0, -1, 0);
    upper->orientation = quat_mul(
        quat_between(quat_rotate(upper->orientation, down),
                     vnormal(vsub(elbow, upper->joint))),
        upper->orientation
    );
    lower->orientation = quat_mul(
        quat_between(quat_rotate(lower->orientation, down),
                     vnormal(vsub(wrist, elbow))),
        lower->orientation
    );
    lower->joint = elbow;
    hand->joint = wrist;
}

static JointPose carried_prop (
    const JointPose *joint,
    const Player *player,
    CameraView view,
    bool first,
    const CollisionWorld *world
)
{
    const Rig *rig = &player->rig;
    JointPose chest = joint[UPPER_TORSO];
    float run = rig->run_blend * rig->activity;
    float contact =
        rig->vault_style == VAULT_SUPPORTED
            ? rig->hand_load / (rig->hand_load + 70)
            : 0;
    float tucked = clampf(rig->support_compression * .30f +
                              contact * .40f,
                          0,
                          .40f);
    JointPose prop;
    if (first)
    {
        Mat4 camera = camera_attachment(view, V3(0, 0, 0));
        Vec3 right =
                 V3(camera.m[0], camera.m[1], camera.m[2]),
             up = V3(camera.m[4], camera.m[5], camera.m[6]),
             back =
                 V3(camera.m[8], camera.m[9], camera.m[10]);
        prop = (JointPose){
            mat_point(camera,
                      V3(.153f + contact * .05f,
                         -.136f - run * .032f -
                             tucked * .037f,
                         -.356f + tucked * .075f)),
            quat_mul(quat_basis(right, up, back),
                     quat_angles(-.115f - run * .24f -
                                     tucked * .21f,
                                 .17f - run * .10f,
                                 .14f +
                                     rig->lean * .054f))};
        Vec3 start = offset(prop, V3(0, 0, .20f));
        Vec3 tip = offset(prop, V3(0, 0, -.47f));
        if (collision_capsule(
                world, start, tip, .042f, -INFINITY
            ))
        {
            /* Keep the prop in the same grip as it is
               pulled towards the body beside a solid
               surface. */
            Vec3 target =
                mat_point(camera, V3(.204f, -.243f, -.31f));
            for (unsigned i = 0; i < 4; i++)
            {
                prop.joint = vmix(prop.joint, target, .33f);
                prop.orientation = quat_blend(
                    prop.orientation,
                    quat_mul(
                        quat_basis(right, up, back),
                        quat_angles(.86f, -.30f, .34f)
                    ),
                    .30f
                );
                if (!collision_capsule(
                        world,
                        offset(prop, V3(0, 0, .18f)),
                        offset(prop, V3(0, 0, -.46f)),
                        .040f,
                        -INFINITY
                    ))
                {
                    break;
                }
            }
        }
    }
    else
    {
        Vec3 ahead =
            quat_rotate(chest.orientation, V3(0, 0, -1));
        Vec3 belly =
            quat_rotate(chest.orientation, V3(0, 1, 0));
        float low = clampf((.68f - belly.y) * 1.55f, 0, 1);
        float aim = atan2f(ahead.x, -ahead.z);
        if (low > .001f)
        {
            Vec3 f = vnormal(vmix(ahead, belly, low));
            aim = atan2f(f.x, -f.z);
        }
        Quat facing =
            quat_angles(-.15f - run * .24f - tucked * .45f,
                        -aim + .19f - run * .13f,
                        rig->lean * .12f + .15f);
        if (player->posture == LYING && !rig->vault_style)
        {
            prop = (JointPose){
                vadd(chest.joint,
                     quat_rotate(facing,
                                 V3(.080f, .04f, -.32f))),
                facing};
            RayHit ground;
            if (collision_ground(world,
                                 vadd(prop.joint,
                                      V3(0, .22f, 0)),
                                 .52f,
                                 &ground))
            {
                prop.joint.y =
                    fmaxf(prop.joint.y,
                          ground.point.y + .145f);
            }
        }
        else
        {
            prop = (JointPose){
                offset(chest,
                       V3(.087f + contact * .045f,
                          .032f - run * .027f,
                          -.221f + tucked * .031f)),
                facing};
        }
    }
    return prop;
}

CharacterPose character_pose (
    const Rig *previous,
    const Player *player,
    float alpha,
    CameraView camera,
    bool first,
    const CollisionWorld *world
)
{
    const Rig *rig = &player->rig;
    JointPose joint[CHARACTER_BONES];
    Vec3 bind[CHARACTER_BONES];
    character_bind(bind);
    for (unsigned i = 0; i < RIG_BODY_COUNT; i++)
    {
        joint[i] = (JointPose){
            vmix(previous->body[i].joint,
                 rig->body[i].joint,
                 alpha),
            quat_blend(previous->body[i].orientation,
                       rig->body[i].orientation,
                       alpha)};
    }
    JointPose prop =
        carried_prop(joint, player, camera, first, world);
    Mat4 eyes = camera_attachment(camera, V3(0, 0, 0));
    const unsigned arm[] = {LEFT_ARM, RIGHT_ARM};
    const unsigned glove[] = {LEFT_GLOVE, RIGHT_GLOVE};
    const Vec3 socket[] = {V3(-.016f, -.031f, -.218f),
                           V3(.009f, -.080f, -.011f)};
    Quat grip[2];
    Vec3 palm_to_wrist[2];
    for (unsigned side = 0; side < 2; side++)
    {
        if (first)
        {
            float sign = side ? 1 : -1;
            joint[arm[side]].joint =
                mat_point(eyes,
                          V3(sign * .176f, -.245f, -.153f));
            joint[arm[side] + 1].joint =
                mat_point(eyes,
                          V3(sign * .202f,
                             side ? -.346f : -.277f,
                             side ? -.237f : -.317f));
            Quat rotation = quat_basis(
                V3(eyes.m[0], eyes.m[1], eyes.m[2]),
                V3(eyes.m[4], eyes.m[5], eyes.m[6]),
                V3(eyes.m[8], eyes.m[9], eyes.m[10])
            );
            joint[arm[side]].orientation = rotation;
            joint[arm[side] + 1].orientation = rotation;
        }
        grip[side] = quat_mul(
            prop.orientation,
            side ? quat_angles(-.26f, .03f, .12f)
                 : quat_angles(1.26f, -.18f, -.76f)
        );
        palm_to_wrist[side] =
            quat_rotate(grip[side], V3(0, .042f, 0));
    }
    /* Keep both sockets in reach by resolving the carried
       object as a unit. Supported traversals can give one
       hand to the physical rig. */
    for (unsigned attempt = 0; attempt < 3; attempt++)
    {
        for (unsigned side = 0; side < 2; side++)
        {
            Vec3 wrist = vadd(offset(prop, socket[side]),
                              palm_to_wrist[side]);
            Vec3 line = vsub(wrist, joint[arm[side]].joint);
            float gap = vlength(line);
            if (gap > .520f)
            {
                prop.joint =
                    vadd(prop.joint,
                         vscale(line, (.520f - gap) / gap));
            }
        }
    }
    CharacterPose result = {.first_person = first,
                            .prop = transform(prop)};
    const RigPart contact[] = {
        LEFT_FOOT, RIGHT_FOOT, PELVIS};
    for (unsigned i = 0; i < 3; i++)
    {
        Vec3 point = joint[contact[i]].joint;
        RayHit surface;
        result.contact[i] = V3(point.x, 10, point.z);
        if (collision_ground(world,
                             vadd(point, V3(0, .05f, 0)),
                             2.5f,
                             &surface))
        {
            result.contact[i].y =
                fmaxf(0, point.y - surface.point.y);
        }
    }
    for (unsigned side = 0; side < 2; side++)
    {
        unsigned upper = arm[side], lower = upper + 1,
                 hand = glove[side];
        Vec3 wrist = vadd(offset(prop, socket[side]),
                          palm_to_wrist[side]);
        joint[hand] = (JointPose){wrist, grip[side]};
        if (!first && rig->vault_style == VAULT_SUPPORTED &&
            (int)side == rig->hand_side)
        {
            float load =
                rig->hand_load / (rig->hand_load + 28.f);
            if (rig->hand_contact)
            {
                load = fmaxf(.88f, load);
            }
            joint[hand].joint =
                vmix(wrist,
                     offset(joint[lower], V3(0, -.247f, 0)),
                     load);
            joint[hand].orientation = quat_blend(
                grip[side], joint[lower].orientation, load
            );
        }
        place_arm(&joint[upper],
                  &joint[lower],
                  &joint[hand]);
        Vec3 cuff = offset(joint[lower], V3(0, -.247f, 0));
        result.grip_error[side] =
            fmaxf(vlength(vsub(wrist, joint[hand].joint)),
                  vlength(vsub(cuff, joint[hand].joint)));
    }
    for (unsigned i = 0; i < CHARACTER_BONES; i++)
    {
        result.bone[i] =
            mat_mul(transform(joint[i]),
                    mat_translate(vscale(bind[i], -1)));
    }
    return result;
}
