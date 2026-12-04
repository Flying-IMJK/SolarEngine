

#include "TypeID.h"

#include "CoreTypes.h"

namespace SE
{
	TypeID TypeID::Invalid = TypeID(0u);

	StableID StableID::Invalid = StableID::Generate<void>();

	bool TypeID::IsCoreType() const
	{
		return CoreTypeRegistry::IsCoreType(*this);
	}
}
