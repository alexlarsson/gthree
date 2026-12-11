#include "physics.h"

#include <btBulletDynamicsCommon.h>
#include <vector>

struct PhysicsWorld {
  btDefaultCollisionConfiguration *config;
  btCollisionDispatcher *dispatcher;
  btBroadphaseInterface *broadphase;
  btSequentialImpulseConstraintSolver *solver;
  btDiscreteDynamicsWorld *world;

  btRigidBody *listener = nullptr;
  PhysicsContact contact = {};
  std::vector<btTriangleMesh *> meshes;
  std::vector<btRigidBody *> bodies;
  std::vector<btCollisionShape *> shapes;
};

extern "C" {

static void
collect_contacts (btDynamicsWorld *world, btScalar dt)
{
  auto *pw = static_cast<PhysicsWorld *> (world->getWorldUserInfo ());
  if (!pw->listener)
    return;
  pw->contact.grounded = false;
  pw->contact.speed = pw->listener->getLinearVelocity ().length ();
  for (int i = 0; i < pw->dispatcher->getNumManifolds (); i++)
    {
      auto *manifold = pw->dispatcher->getManifoldByIndexInternal (i);
      bool first = manifold->getBody0 () == pw->listener;
      if (!first && manifold->getBody1 () != pw->listener)
        continue;
      int surface = (first ? manifold->getBody1 () : manifold->getBody0 ())->getUserIndex ();
      for (int j = 0; j < manifold->getNumContacts (); j++)
        {
          const auto &p = manifold->getContactPoint (j);
          if (p.getDistance () > .02f)
            continue;
          float ny = (first ? 1 : -1) * p.m_normalWorldOnB.y ();
          if (ny > .45f)
            {
              pw->contact.grounded = true;
              pw->contact.surface =
                  surface < 0 ? SURFACE_METAL : static_cast<PhysicsSurface> (surface);
            }
          float impulse = p.getAppliedImpulse ();
          if (impulse > pw->contact.impact)
            {
              pw->contact.impact = impulse;
              pw->contact.wall_hit = ny < .45f;
            }
        }
    }
}

void
physics_world_listen (PhysicsWorld *pw, int id)
{
  pw->listener = pw->bodies[id];
  pw->contact = {};
}

PhysicsContact
physics_world_get_contact (PhysicsWorld *pw)
{
  return pw->contact;
}

PhysicsWorld *
physics_world_new (float gravity_y)
{
  auto *pw = new PhysicsWorld;

  pw->config = new btDefaultCollisionConfiguration;
  pw->dispatcher = new btCollisionDispatcher (pw->config);
  pw->broadphase = new btDbvtBroadphase;
  pw->solver = new btSequentialImpulseConstraintSolver;
  pw->world = new btDiscreteDynamicsWorld (pw->dispatcher, pw->broadphase, pw->solver, pw->config);
  pw->world->setInternalTickCallback (collect_contacts, pw);
  pw->world->setGravity (btVector3 (0, gravity_y, 0));

  return pw;
}

static void
clear_bodies (PhysicsWorld *pw)
{
  pw->listener = nullptr;
  for (auto *body : pw->bodies)
    {
      if (body->isInWorld ())
        pw->world->removeRigidBody (body);
      delete body->getMotionState ();
      delete body;
    }
  pw->bodies.clear ();

  for (auto *shape : pw->shapes)
    delete shape;
  pw->shapes.clear ();
  for (auto *mesh : pw->meshes)
    delete mesh;
  pw->meshes.clear ();
}

void
physics_world_free (PhysicsWorld *pw)
{
  clear_bodies (pw);
  delete pw->world;
  delete pw->solver;
  delete pw->broadphase;
  delete pw->dispatcher;
  delete pw->config;
  delete pw;
}

void
physics_world_clear (PhysicsWorld *pw)
{
  clear_bodies (pw);
}

int
physics_world_add_box (PhysicsWorld *pw,
                       float x,
                       float y,
                       float z,
                       float w,
                       float h,
                       float d,
                       float rot_x,
                       float rot_y,
                       float rot_z,
                       float friction,
                       float restitution)
{
  auto *shape = new btBoxShape (btVector3 (w / 2, h / 2, d / 2));
  pw->shapes.push_back (shape);

  btTransform transform;
  transform.setIdentity ();
  transform.setOrigin (btVector3 (x, y, z));

  btQuaternion qx, qy, qz;
  qx.setRotation (btVector3 (1, 0, 0), rot_x);
  qy.setRotation (btVector3 (0, 1, 0), rot_y);
  qz.setRotation (btVector3 (0, 0, 1), rot_z);
  transform.setRotation (qy * qx * qz);

  auto *motion = new btDefaultMotionState (transform);
  btRigidBody::btRigidBodyConstructionInfo info (0, motion, shape);
  info.m_friction = friction;
  info.m_restitution = restitution;

  auto *body = new btRigidBody (info);
  pw->world->addRigidBody (body);

  int id = (int) pw->bodies.size ();
  pw->bodies.push_back (body);
  return id;
}

int
physics_world_add_sphere (PhysicsWorld *pw,
                          float radius,
                          float mass,
                          float x,
                          float y,
                          float z,
                          float friction,
                          float restitution)
{
  auto *shape = new btSphereShape (radius);
  pw->shapes.push_back (shape);

  btVector3 inertia (0, 0, 0);
  shape->calculateLocalInertia (mass, inertia);

  btTransform transform;
  transform.setIdentity ();
  transform.setOrigin (btVector3 (x, y, z));

  auto *motion = new btDefaultMotionState (transform);
  btRigidBody::btRigidBodyConstructionInfo info (mass, motion, shape, inertia);
  info.m_friction = friction;
  info.m_restitution = restitution;
  info.m_rollingFriction = 0.05f;
  info.m_spinningFriction = 0.02f;

  auto *body = new btRigidBody (info);
  body->setActivationState (DISABLE_DEACTIVATION);
  pw->world->addRigidBody (body);

  int id = (int) pw->bodies.size ();
  pw->bodies.push_back (body);
  return id;
}

void
physics_world_add_terrain (PhysicsWorld *pw,
                           const float *vertices,
                           int n_vertices,
                           PhysicsSurface surface)
{
  auto *mesh = new btTriangleMesh;
  for (int i = 0; i < n_vertices; i += 3)
    {
      const float *v = vertices + i * 3;
      mesh->addTriangle (btVector3 (v[0], v[1], v[2]), btVector3 (v[3], v[4], v[5]),
                         btVector3 (v[6], v[7], v[8]));
    }
  pw->meshes.push_back (mesh);
  auto *shape = new btBvhTriangleMeshShape (mesh, true);
  pw->shapes.push_back (shape);
  btRigidBody::btRigidBodyConstructionInfo info (0, nullptr, shape);
  info.m_friction = surface == SURFACE_METAL ? .35f : .9f;
  info.m_restitution = surface == SURFACE_SPRING ? 1.45f : surface == SURFACE_RUBBER ? .22f : .68f;
  auto *body = new btRigidBody (info);
  body->setUserIndex (surface);
  pw->world->addRigidBody (body);
  pw->bodies.push_back (body);
}

void
physics_world_remove_body (PhysicsWorld *pw, int id)
{
  pw->world->removeRigidBody (pw->bodies[id]);
}

void
physics_world_make_kinematic (PhysicsWorld *pw, int id)
{
  auto *body = pw->bodies[id];
  pw->world->removeRigidBody (body);
  body->setMassProps (0, btVector3 (0, 0, 0));
  body->setCollisionFlags ((body->getCollisionFlags () & ~btCollisionObject::CF_STATIC_OBJECT) |
                           btCollisionObject::CF_KINEMATIC_OBJECT);
  body->setActivationState (DISABLE_DEACTIVATION);
  pw->world->addRigidBody (body);
}

void
physics_world_move_kinematic (PhysicsWorld *pw, int id, float x, float y, float z, float yaw)
{
  btTransform transform = pw->bodies[id]->getWorldTransform ();
  transform.setRotation (btQuaternion (btVector3 (0, 1, 0), yaw));
  transform.setOrigin (btVector3 (x, y, z));
  pw->bodies[id]->getMotionState ()->setWorldTransform (transform);
}

void
physics_world_step (PhysicsWorld *pw, float dt)
{
  pw->contact.impact = 0;
  pw->world->stepSimulation (dt, 10, 1.0f / 240.0f);
}

void
physics_world_get_position (PhysicsWorld *pw, int id, float *x, float *y, float *z)
{
  btTransform transform;
  pw->bodies[id]->getMotionState ()->getWorldTransform (transform);
  const btVector3 &pos = transform.getOrigin ();
  *x = pos.x ();
  *y = pos.y ();
  *z = pos.z ();
}

void
physics_world_get_rotation (PhysicsWorld *pw, int id, float *x, float *y, float *z, float *w)
{
  btTransform transform;
  pw->bodies[id]->getMotionState ()->getWorldTransform (transform);
  const btQuaternion &rot = transform.getRotation ();
  *x = rot.x ();
  *y = rot.y ();
  *z = rot.z ();
  *w = rot.w ();
}

void
physics_world_get_linear_velocity (PhysicsWorld *pw, int id, float *vx, float *vy, float *vz)
{
  const btVector3 &v = pw->bodies[id]->getLinearVelocity ();
  *vx = v.x ();
  *vy = v.y ();
  *vz = v.z ();
}

void
physics_world_set_linear_velocity (PhysicsWorld *pw, int id, float vx, float vy, float vz)
{
  pw->bodies[id]->setLinearVelocity (btVector3 (vx, vy, vz));
}

void
physics_world_set_angular_velocity (PhysicsWorld *pw, int id, float vx, float vy, float vz)
{
  pw->bodies[id]->setAngularVelocity (btVector3 (vx, vy, vz));
}

void
physics_world_apply_central_force (PhysicsWorld *pw, int id, float fx, float fy, float fz)
{
  pw->bodies[id]->applyCentralForce (btVector3 (fx, fy, fz));
}

void
physics_world_roll (PhysicsWorld *pw, int id, float x, float z, int brake)
{
  btRigidBody *body = pw->bodies[id];
  for (int i = 0; i < pw->dispatcher->getNumManifolds (); i++)
    {
      auto *contacts = pw->dispatcher->getManifoldByIndexInternal (i);
      bool first = contacts->getBody0 () == body;
      if (!first && contacts->getBody1 () != body)
        continue;
      for (int j = 0; j < contacts->getNumContacts (); j++)
        {
          const auto &contact = contacts->getContactPoint (j);
          auto normal = first ? contact.m_normalWorldOnB : -contact.m_normalWorldOnB;
          if (contact.getDistance () > .02f || normal.y () < .45f)
            continue;
          btVector3 drive (x, 0, z);
          int surface = (first ? contacts->getBody1 () : contacts->getBody0 ())->getUserIndex ();
          if (surface == SURFACE_STONE)
            drive -= body->getLinearVelocity () * .13f;
          else if (surface == SURFACE_RUBBER)
            drive -= body->getLinearVelocity () * 2.8f;
          else if (surface == SURFACE_METAL)
            drive *= .66f;
          if (brake)
            drive -= body->getLinearVelocity () * 4;
          body->applyTorque (normal.cross (drive));
          return;
        }
    }
}

void
physics_world_set_position (PhysicsWorld *pw, int id, float x, float y, float z)
{
  btTransform transform;
  pw->bodies[id]->getMotionState ()->getWorldTransform (transform);
  transform.setOrigin (btVector3 (x, y, z));
  pw->bodies[id]->setWorldTransform (transform);
  pw->bodies[id]->getMotionState ()->setWorldTransform (transform);
  pw->bodies[id]->setLinearVelocity (btVector3 (0, 0, 0));
  pw->bodies[id]->setAngularVelocity (btVector3 (0, 0, 0));
  pw->bodies[id]->clearForces ();
}

void
physics_world_set_damping (PhysicsWorld *pw, int id, float linear, float angular)
{
  pw->bodies[id]->setDamping (linear, angular);
}

void
physics_world_respawn (PhysicsWorld *pw, int id, float x, float y, float z)
{
  physics_world_set_position (pw, id, x, y, z);
  auto *body = pw->bodies[id];
  body->setInterpolationWorldTransform (body->getWorldTransform ());
  if (!body->isInWorld ())
    pw->world->addRigidBody (body);
  body->activate (true);
}

} /* extern "C" */
