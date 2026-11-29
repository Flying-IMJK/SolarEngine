using System;
using System.Numerics;
using System.Runtime.Serialization;

namespace SE
{
    partial class Actor
    {
        /// <summary>
        /// The rotation as Euler angles in degrees.
        /// </summary>
        /// <remarks>
        /// The x, y, and z angles represent a rotation z degrees around the z axis, x degrees around the x axis, and y degrees around the y axis (in that order).
        /// Angles order (xyz): pitch, yaw and roll.
        /// </remarks>
        [HideInEditor, NoAnimate]
        public Float3 EulerAngles
        {
            get => Orientation.EulerAngles;
            set
            {
                Quaternion.Euler(ref value, out var orientation);
                Internal_SetOrientation(__unmanagedPtr, orientation);
            }
        }

        /// <summary>
        /// The local rotation as Euler angles in degrees.
        /// </summary>
        /// <remarks>
        /// The x, y, and z angles represent a rotation z degrees around the z axis, x degrees around the x axis, and y degrees around the y axis (in that order).
        /// Angles order (xyz): pitch, yaw and roll.
        /// </remarks>
        [HideInEditor, NoAnimate]
        public Float3 LocalEulerAngles
        {
            get => GetLocalQuaternion().EulerAngles;
            set
            {
                Quaternion.Euler(ref value, out var orientation);
                SetLocalQuaternion(orientation);
            }
        }

        /// <summary>
        /// Returns true if actor has any children
        /// </summary>
        [HideInEditor]
        public bool HasChildren => Internal_GetChildrenCount(__unmanagedPtr) != 0;

        /// <summary>
        /// Resets actor local transform.
        /// </summary>
        public void ResetLocalTransform()
        {
            LocalTransform = Transform.Identity;
        }

        /// <summary>
        /// Creates a new child actor of the given type.
        /// </summary>
        /// <param name="type">Type of the actor.</param>
        /// <returns>The child actor.</returns>
        public Actor AddChild(Type type)
        {
            if (type.IsAbstract)
            {
                return null;
            }

            var result = (Actor)New(type);
            result.SetParent(this, false, false);
            return result;
        }

        /// <summary>
        /// Creates a new child actor of the given type.
        /// </summary>
        /// <typeparam name="T">Type of the actor to search for. Includes any actors derived from the type.</typeparam>
        /// <returns>The child actor.</returns>
        public T AddChild<T>() where T : Actor
        {
            if (typeof(T).IsAbstract)
            {
                return null;
            }

            var result = New<T>();
            result.SetParent(this, false, false);
            return result;
        }

        /// <summary>
        /// Finds the child actor of the given type.
        /// </summary>
        /// <typeparam name="T">Type of the actor to search for. Includes any actors derived from the type.</typeparam>
        /// <returns>The child actor or null if failed to find.</returns>
        public T GetChild<T>() where T : Actor
        {
            return GetChild(typeof(T)) as T;
        }

        /// <summary>
        /// Tries to the child actor of the given type.
        /// </summary>
        /// <typeparam name="T">Type of the actor to search for. Includes any actors derived from the type.</typeparam>
        /// <param name="actor">The returned actor, valid only if method returns true.</param>
        /// <returns>True if found an child actor of that type or false if failed to find.</returns>
        public bool TryGetChild<T>(out T actor) where T : Actor
        {
            actor = GetChild(typeof(T)) as T;
            return (object)actor != null;
        }

        /// <summary>
        /// Finds the child actor of the given type or creates a new one.
        /// </summary>
        /// <typeparam name="T">Type of the actor to search for. Includes any actors derived from the type.</typeparam>
        /// <returns>The child actor.</returns>
        public T GetOrAddChild<T>() where T : Actor
        {
            var result = GetChild<T>();
            if (result == null)
            {
                if (typeof(T).IsAbstract)
                {
                    return null;
                }

                result = New<T>();
                result.SetParent(this, false, false);
            }
            return result;
        }

        /// <summary>
        /// Tries to find the actor of the given type in this actor hierarchy (checks this actor and all children hierarchy).
        /// </summary>
        /// <typeparam name="T">Type of the object.</typeparam>
        /// <param name="activeOnly">Finds only a active actor.</param>
        /// <returns>Actor instance if found, null otherwise.</returns>
        public T FindActor<T>(bool activeOnly = false) where T : Actor
        {
            return FindActor(typeof(T), activeOnly) as T;
        }

        /// <summary>
        /// Tries to find the actor of the given type and name in this actor hierarchy (checks this actor and all children hierarchy).
        /// </summary>
        /// <param name="name">Name of the object.</param>
        /// <typeparam name="T">Type of the object.</typeparam>
        /// <returns>Actor instance if found, null otherwise.</returns>
        public T FindActor<T>(string name) where T : Actor
        {
            return FindActor(typeof(T), name) as T;
        }

        /// <summary>
        /// Searches for all actors of a specific type in this actor children list.
        /// </summary>
        /// <typeparam name="T">Type of the actor to search for. Includes any actors derived from the type.</typeparam>
        /// <returns>All actors matching the specified type</returns>
        public T[] GetChildren<T>() where T : Actor
        {
            var count = ChildrenCount;
            var length = 0;
            for (int i = 0; i < count; i++)
            {
                if (GetChild(i) is T)
                {
                    length++;
                }
            }
            if (length == 0)
            {
                return Array.Empty<T>();
            }
            var output = new T[length];
            length = 0;
            for (int i = 0; i < count; i++)
            {
                if (GetChild(i) is T obj)
                {
                    output[length++] = obj;
                }
            }
            return output;
        }


        /// <summary>
        /// Gets the matrix that transforms a point from the world space to local space of the actor.
        /// </summary>
        public Matrix WorldToLocalMatrix
        {
            get
            {
                GetWorldToLocalMatrix(out var worldToLocal);
                return worldToLocal;
            }
        }

        /// <summary>
        /// Gets the matrix that transforms a point from the local space of the actor to world space.
        /// </summary>
        public Matrix LocalToWorldMatrix
        {
            get
            {
                GetLocalToWorldMatrix(out var localToWorld);
                return localToWorld;
            }
        }

        /// <summary>
        /// Rotates the actor around axis passing through point in world-space by angle (in degrees).
        /// </summary>
        /// <remarks>Modifies both the position and the rotation of the actor (scale remains the same).</remarks>
        /// <param name="point">The point (world-space).</param>
        /// <param name="axis">The axis (normalized).</param>
        /// <param name="angle">The angle (in degrees).</param>
        /// /// <param name="orientActor">Whether to orient the actor the same amount as rotation.</param>
        public void RotateAround(Float3 point, Float3 axis, float angle, bool orientActor = true)
        {
            var transform = Transform;
            var q = Quaternion.RotationAxis(axis, angle * Mathf.DegreesToRadians);
            if (Float3.NearEqual(point, transform.Translation) && orientActor)
            {
                transform.Orientation *= q;
            }
            else
            {
                var dif = (transform.Translation - point) * q;
                transform.Translation = point + dif;
                if (orientActor)
                {
                    transform.Orientation *= q;
                }
            }
            Transform = transform;
        }

        /// <inheritdoc />
        public override string ToString()
        {
            return $"{Name} ({GetType().Name})";
        }
    }
}