using System;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Text.Json.Serialization.Metadata;

namespace SE.Editor
{
    // Mutable values are detached from the live editor. Always decode a fresh copy on replay.
    internal sealed class StoredValue
    {
        private sealed class ReferenceConverter : JsonConverter<SE.Object>
        {
            public override bool CanConvert(Type type) => typeof(SE.Object).IsAssignableFrom(type);

            public override void Write(Utf8JsonWriter writer, SE.Object value, JsonSerializerOptions options)
            {
                writer.WriteStringValue(value.ID);
            }

            public override SE.Object Read(ref Utf8JsonReader reader, Type type, JsonSerializerOptions options)
            {
                Guid id = reader.GetGuid();
                SE.Object target = SE.Object.TryFind(ref id, type);
                if (target == null && typeof(Asset).IsAssignableFrom(type))
                {
                    target = AssetContent.Load(id);
                }
                if (target == null || !type.IsInstanceOfType(target))
                {
                    throw new JsonException($"Missing {type.Name} {id}");
                }
                return target;
            }
        }

        private static readonly JsonSerializerOptions s_Options = new()
        {
            // Structural changes store the whole container. Excluded members must not
            // be read by the serializer when they occur inside its elements.
            TypeInfoResolver = new DefaultJsonTypeInfoResolver { Modifiers = { FilterMembers } },
            IncludeFields = true,
            IgnoreReadOnlyProperties = true,
            ReferenceHandler = ReferenceHandler.Preserve,
            NumberHandling = JsonNumberHandling.AllowNamedFloatingPointLiterals,
            Converters = { new ReferenceConverter() }
        };

        private readonly Type m_Type;
        private readonly object m_Value;
        private readonly string m_Data;

        private static void FilterMembers(JsonTypeInfo type)
        {
            for (int i = type.Properties.Count - 1; i >= 0; i--)
            {
                JsonPropertyInfo property = type.Properties[i];
                if (property.AttributeProvider?.IsDefined(typeof(NoUndoAttribute), true) == true ||
                    property.AttributeProvider?.IsDefined(typeof(NonSerializedAttribute), true) == true)
                {
                    type.Properties.RemoveAt(i);
                }
            }
        }

        internal static bool IsScalar(object value)
        {
            Type type = value.GetType();
            return type.IsPrimitive || type.IsEnum || value is string or decimal or Guid or DateTime or TimeSpan or DateTimeOffset or
                Float2 or Float3 or Float4 or Quaternion or Transform or Color or Matrix;
        }

        public StoredValue(object value)
        {
            m_Type = value?.GetType();
            if (value == null || IsScalar(value))
            {
                m_Value = value;
            }
            else
            {
                m_Data = JsonSerializer.Serialize(value, m_Type, s_Options);
            }
        }

        public bool SameAs(StoredValue other)
        {
            return m_Type == other.m_Type && Equals(m_Value, other.m_Value) && m_Data == other.m_Data;
        }

        public object Read()
        {
            if (m_Data == null)
            {
                return m_Value;
            }
            return JsonSerializer.Deserialize(m_Data, m_Type, s_Options);
        }
    }
}
