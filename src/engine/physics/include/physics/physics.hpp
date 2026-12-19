#pragma once

#include "core/memory.hpp"
#include "renderer/renderer_types.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>

struct PhysicsBody {
  JPH::BodyID          id    = JPH::BodyID();
  JPH::Ref<JPH::Shape> shape = nullptr;
};

void init_physics(MemoryArenas arenas);
void shut_physics();
void physics_step(float dt, int steps = 1);

void create_character(JPH::Ref<JPH::CharacterVirtual>& c,
                      glm::vec3                        position,
                      glm::quat                        rotation);
void destroy_character(JPH::Ref<JPH::CharacterVirtual>& c);

void set_character_rotation(JPH::Ref<JPH::CharacterVirtual>& c,
                            glm::quat                        rotation);
void set_character_position(JPH::Ref<JPH::CharacterVirtual>& c,
                            glm::vec3                        position);
void get_character_transform(JPH::Ref<JPH::CharacterVirtual>& c, glm::mat4x4 t);

void move_character(JPH::Ref<JPH::CharacterVirtual>& c,
                    glm::vec3                        desired_velocity,
                    glm::vec3                        gravity,
                    float                            physics_dt);

glm::vec3   get_character_position(JPH::Ref<JPH::CharacterVirtual>& c);
glm::vec3   get_character_velocity(JPH::Ref<JPH::CharacterVirtual>& c);
glm::quat   get_character_rotation(JPH::Ref<JPH::CharacterVirtual>& c);
glm::mat4x4 get_character_transform(JPH::Ref<JPH::CharacterVirtual>& c);

void create_static_shape(PhysicsBody*              pb,
                         JPH::VertexList*          jolt_vertices,
                         JPH::IndexedTriangleList* jolt_triangles,
                         glm::mat4x4               transorm);

void create_static_mesh(PhysicsBody* pb,
                        MeshVertex*  vertices,
                        uint32_t     num_vertices);

void create_dynamic_box(PhysicsBody*     pb,
                        const glm::vec3& position,
                        const glm::vec3& half_extent,
                        float            mass = 1.0f);

void create_static_box(PhysicsBody*     pb,
                       const glm::vec3& position,
                       const glm::quat& rotation,
                       const glm::vec3& half_extent);

void create_static_box(PhysicsBody*     pb,
                       const glm::vec3& position,
                       const glm::vec3& half_extent);

void create_kinematic_box(PhysicsBody*     pb,
                          const glm::vec3& position,
                          const glm::vec3& half_extent);

void destroy_body(PhysicsBody* physics_body);

glm::mat4 get_body_transform(const PhysicsBody* physics_body);
glm::vec3 get_body_position(const PhysicsBody* physics_body);
glm::quat get_body_rotation(const PhysicsBody* physics_body);

void set_body_transform(PhysicsBody*     physics_body,
                        const glm::vec3& position,
                        const glm::quat& rotation);

void set_body_velocity(PhysicsBody* physics_body, const glm::vec3& velocity);
glm::vec3 get_body_velocity(const PhysicsBody* physics_body);

void apply_force(PhysicsBody* physics_body, const glm::vec3& force);
void apply_impulse(PhysicsBody* physics_body, const glm::vec3& impulse);

void render_physics_debug(Renderer* r);
