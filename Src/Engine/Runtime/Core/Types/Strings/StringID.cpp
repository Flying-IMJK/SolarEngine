#include "Runtime/Core/Types/Strings/StringID.h"
#include "Runtime/Core/Memory/Memory.h"
#include "Runtime/Core/Thread/Threading.h"
#include "Runtime/Core/Types/Strings/String.h"
#include "Runtime/Core/Types/Collections/Dictionary.h"

//-------------------------------------------------------------------------

namespace SE
{
    struct StringIDDefaultHash
    {
        uint32 operator()(const uint32& key) const
        {
            return key;
        }
    };

	Dictionary<uint32, String, HeapAllocation, StringIDDefaultHash> g_stringCache;
	CriticalSection g_stringCacheMutex;

    //-------------------------------------------------------------------------

    StringID StringID::Invalid = StringID();

    StringID::StringID(Char const *pStr)
    {
        if (pStr != nullptr)
        {
            m_ID = GetHash(pStr, StringUtils::Length(pStr));

            Threading::ScopeLock lock(g_stringCacheMutex);
            auto iter = g_stringCache.Find(m_ID);
            
            if (iter == g_stringCache.end())
            {
                g_stringCache[m_ID] = String(pStr);
            }
        }
    }

    StringID::StringID(String const &str) : StringID(str.Get())
    {
    }

	StringView StringID::ToString() const
    {
        if (m_ID == 0)
        {
            return String::Empty;
        }

        {
            // Get cached string
            Threading::ScopeLock lock(g_stringCacheMutex);
            auto iter = g_stringCache.Find(m_ID);
            if (iter != g_stringCache.end())
            {
                return iter->Value;
            }
        }

        // ID likely directly created via uint32_t
        return String::Empty;
    }

    const Char* GetStringIDToString(StringID id)
    {
        {
            // Get cached string
            Threading::ScopeLock lock(g_stringCacheMutex);
            auto iter = g_stringCache.Find(id);
            if (iter != g_stringCache.end())
            {
                return iter->Value.Get();
            }
        }
        return String::Empty.Get();
    }
}
