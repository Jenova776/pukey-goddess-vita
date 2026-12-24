#ifndef PK_BPCLASS_H
#define PK_BPCLASS_H

/* Schema de classes Blueprint (BlueprintGeneratedClass / WidgetBlueprintGeneratedClass) lido do proprio pacote:
 * as ChildProperties (FProperty) do export *_C viram um tipo do PkSchema ("BP:<pacote>#<hash>"), com o super
 * (nativo ou outro BP). Referencia e formato: tools/bpclass_inspect.py e tools/bpschema.py. */

#include <stdint.h>

#include "pk_iostore.h"
#include "pk_uprops.h"
#include "pk_zen.h"

/* Tipo do schema para um FPackageObjectIndex de classe (class_index de export ou import): nativo (ScriptObjects),
 * BP de outro pacote (carregado do IoStore) ou BP do proprio pacote. -1 se desconhecido (logado). */
int pk_bp_class_type(PkSchema *s, PkIoStore *ios, const PkZenPackage *z, uint64_t class_index);

/* Atalho: tipo da classe do export ei. */
int pk_bp_export_type(PkSchema *s, PkIoStore *ios, const PkZenPackage *z, uint32_t ei);

#endif /* PK_BPCLASS_H */
