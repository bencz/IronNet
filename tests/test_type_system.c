/*
 * IronNet CLR Interpreter
 * test_type_system.c - Method tables, interface maps and type forwarding
 *
 * Takes the corlib, examples/MethodTableTest.exe and, when .NET is installed, its System.Runtime.dll facade. Asks
 * iron_type_find_implementation which method a virtual or interface call runs on instances of the program's types, the
 * questions the program answers on .NET (its expected output is examples/expected/MethodTableTest.out), resolves types
 * through the facade's forwarders, then runs the program through iron_run_assembly.
 */

#include <stdio.h>
#include <string.h>
#include "iron/iron.h"

static int g_failures = 0;

#define CHECK(cond, what) do { \
    if (!(cond)) { \
        printf("FAILED: %s (%s, line %d)\n", what, #cond, __LINE__); \
        g_failures++; \
    } \
} while (0)

static iron_runtime_type_t *find_type(iron_assembly_t *assembly, const char *namespace_, const char *name)
{
    iron_runtime_type_t *type = iron_assembly_find_type(assembly, namespace_, name);

    if (!type) {
        printf("FAILED: type %s.%s not found\n", namespace_, name);
        g_failures++;
    }
    return type;
}

/* The method name declared by type itself (not inherited). */
static iron_runtime_method_t *declared_method(iron_runtime_type_t *type, const char *name)
{
    iron_u32 index;

    for (index = 0; type && index < type->method_count; index++) {
        if (type->methods[index] && type->methods[index]->name && strcmp(type->methods[index]->name, name) == 0) {
            return type->methods[index];
        }
    }
    printf("FAILED: method %s not found on %s\n", name, type && type->name ? type->name : "<null>");
    g_failures++;
    return NULL;
}

/* Checks that a call of method on an instance of type runs owner::name. */
static void expect(iron_runtime_type_t *type, iron_runtime_method_t *method, const iron_runtime_type_t *owner, const char *name, const char *what)
{
    iron_runtime_method_t *implementation;

    if (!type || !method || !owner) {
        g_failures++;
        printf("FAILED: %s (missing type or method)\n", what);
        return;
    }
    implementation = iron_type_find_implementation(type, method);
    if (!implementation || implementation->declaring_type != owner || !implementation->name || strcmp(implementation->name, name) != 0) {
        printf("FAILED: %s: got %s::%s\n", what, implementation && implementation->declaring_type && implementation->declaring_type->name ?
               implementation->declaring_type->name : "<none>", implementation && implementation->name ? implementation->name : "<none>");
        g_failures++;
    }
}

int main(int argc, char **argv)
{
    iron_domain_t *domain;
    iron_assembly_t *corlib;
    iron_assembly_t *program;
    iron_runtime_type_t *b;
    iron_runtime_type_t *new_slot;
    iron_runtime_type_t *overrides_new_slot;
    iron_runtime_type_t *interface_i;
    iron_runtime_type_t *explicit_base;
    iron_runtime_type_t *generic_base;
    iron_runtime_type_t *generic_derived;
    iron_runtime_type_t *int_box;
    iron_runtime_type_t *object;
    iron_runtime_type_t *shape;
    iron_runtime_type_t *int32;
    iron_runtime_method_t *object_to_string;

    if (argc != 3 && argc != 4) {
        fprintf(stderr, "usage: %s <corlib> <MethodTableTest.exe> [a .NET System.Runtime.dll facade]\n", argv[0]);
        return 2;
    }
    if (!IRON_RESULT_OK(iron_init()) || !IRON_RESULT_OK(iron_domain_create(&domain, NULL, NULL))) {
        fprintf(stderr, "cannot initialize the runtime\n");
        return 2;
    }
    if (!IRON_RESULT_OK(iron_domain_load_assembly(domain, argv[1], &corlib)) || !IRON_RESULT_OK(iron_domain_load_assembly(domain, argv[2], &program))) {
        fprintf(stderr, "cannot load %s or %s\n", argv[1], argv[2]);
        return 2;
    }

    b = find_type(program, "MethodTables", "B");
    expect(find_type(program, "MethodTables", "HidesM"), declared_method(b, "M"), b, "M", "a new method does not override");

    new_slot = find_type(program, "MethodTables", "NewSlotV");
    overrides_new_slot = find_type(program, "MethodTables", "OverridesNewSlot");
    expect(new_slot, declared_method(b, "V"), b, "V", "a newslot method does not take the base slot");
    expect(new_slot, declared_method(new_slot, "V"), new_slot, "V", "a newslot method has its own slot");
    expect(overrides_new_slot, declared_method(b, "V"), b, "V", "an override of a newslot method leaves the base slot");
    expect(overrides_new_slot, declared_method(new_slot, "V"), overrides_new_slot, "V", "an override of a newslot method takes its slot");

    object = iron_domain_well_known_type(domain, IRON_WELL_KNOWN_OBJECT);
    object_to_string = declared_method(object, "ToString");
    expect(find_type(program, "MethodTables", "HidesToString"), object_to_string, object, "ToString", "a new ToString does not override");
    shape = find_type(program, "MethodTables", "Shape");
    expect(find_type(program, "MethodTables", "Square"), object_to_string, shape, "ToString", "an inherited override");
    expect(find_type(program, "MethodTables", "Square"), declared_method(shape, "Name"), find_type(program, "MethodTables", "Square"), "Name",
           "an abstract method's override");

    interface_i = find_type(program, "MethodTables", "I");
    explicit_base = find_type(program, "MethodTables", "ExplicitBase");
    expect(find_type(program, "MethodTables", "PublicInDerived"), declared_method(interface_i, "M"), explicit_base, "MethodTables.I.M",
           "an explicit implementation is not replaced by a public method of a derived class that does not list the interface");
    expect(find_type(program, "MethodTables", "Reimplements"), declared_method(interface_i, "M"), find_type(program, "MethodTables", "Reimplements"), "M",
           "a class that lists the interface again re-implements it");
    expect(find_type(program, "MethodTables", "TwoDerived"), declared_method(find_type(program, "MethodTables", "IA"), "Foo"),
           find_type(program, "MethodTables", "TwoBase"), "MethodTables.IA.Foo", "each explicit implementation stays with its interface");
    expect(find_type(program, "MethodTables", "TwoDerived"), declared_method(find_type(program, "MethodTables", "IB"), "Foo"),
           find_type(program, "MethodTables", "TwoDerived"), "MethodTables.IB.Foo", "the derived class's explicit implementation");
    expect(find_type(program, "MethodTables", "CloneDerived"), declared_method(find_type(program, "MethodTables", "CloneBase"), "Clone"),
           find_type(program, "MethodTables", "CloneBase"), "Clone", "an explicit interface implementation does not override a class method");
    expect(find_type(program, "MethodTables", "OverridesImplicit"), declared_method(interface_i, "M"), find_type(program, "MethodTables", "OverridesImplicit"), "M",
           "an override of an inherited implementation implements the interface");
    expect(find_type(program, "MethodTables", "ValueImpl"), declared_method(interface_i, "M"), find_type(program, "MethodTables", "ValueImpl"), "M",
           "a value type's implementation");
    CHECK(iron_type_find_implementation(b, declared_method(interface_i, "M")) == NULL, "no implementation outside the interface map");

    int32 = iron_domain_well_known_type(domain, IRON_WELL_KNOWN_INT32);
    {
        iron_runtime_type_t *out_definition = find_type(program, "MethodTables", "IOut`1");
        iron_runtime_type_t *out_of_object = iron_type_make_generic(domain, out_definition, &object, 1);

        CHECK(out_of_object != NULL, "IOut<object> is made");
        expect(find_type(program, "MethodTables", "Producer"), declared_method(out_of_object, "Get"), find_type(program, "MethodTables", "Producer"), "Get",
               "a call through a covariant interface");
    }

    {
        iron_runtime_type_t *out_definition = find_type(program, "MethodTables", "IOut`1");
        iron_runtime_type_t *out_of_object = iron_type_make_generic(domain, out_definition, &object, 1);
        iron_runtime_type_t *variant_derived = find_type(program, "MethodTables", "VariantDerived");

        expect(variant_derived, declared_method(out_of_object, "Get"), variant_derived, "MethodTables.IOut<System.String>.Get",
               "a variant match in a derived class comes before an exact match in a base class (II.12.2)");
    }
    expect(find_type(program, "MethodTables", "RelistsWithoutMethods"), declared_method(interface_i, "M"), find_type(program, "MethodTables", "ExplicitAndPublic"),
           "MethodTables.I.M", "a class that lists the interface again and defines nothing keeps the base's explicit implementation");

    generic_base = find_type(program, "MethodTables", "GenericBase");
    generic_derived = find_type(program, "MethodTables", "GenericDerived");
    {
        iron_runtime_method_t *g_of_int = iron_method_make_generic(domain, declared_method(generic_base, "G"), &int32, 1);
        iron_runtime_method_t *implementation;

        CHECK(g_of_int != NULL, "GenericBase.G<int> is made");
        implementation = iron_type_find_implementation(generic_derived, g_of_int);
        CHECK(implementation && implementation->declaring_type == generic_derived && implementation->is_generic_instance &&
              implementation->generic_arg_count == 1 && implementation->generic_args[0] == int32, "a generic virtual method's override, instantiated");
    }

    int_box = find_type(program, "MethodTables", "IntBox");
    expect(int_box, declared_method(int_box ? int_box->base_type : NULL, "Show"), int_box, "Show", "an override of a generic base's method");
    {
        iron_runtime_type_t *comparer_definition = find_type(program, "MethodTables", "ReverseComparer`1");
        iron_runtime_type_t *comparer = iron_type_make_generic(domain, comparer_definition, &int32, 1);
        iron_runtime_type_t *icomparer_definition = iron_assembly_find_type(corlib, "System.Collections.Generic", "IComparer`1");
        iron_runtime_type_t *icomparer = icomparer_definition ? iron_type_make_generic(domain, icomparer_definition, &int32, 1) : NULL;

        CHECK(comparer != NULL && icomparer != NULL, "ReverseComparer<int> and IComparer<int> are made");
        expect(comparer, declared_method(icomparer, "Compare"), comparer, "System.Collections.Generic.IComparer<T>.Compare",
               "an explicit implementation of a generic interface in a generic class");
    }

    {
        iron_runtime_type_t *expand_definition = find_type(program, "MethodTables", "Expand`1");

        CHECK(expand_definition && !iron_type_make_generic(domain, expand_definition, &int32, 1), "an expanding generic base is refused (II.9.2)");
        CHECK(expand_definition && !iron_type_make_generic(domain, expand_definition, &int32, 1), "and stays refused");
    }

    /* A facade forwards its types (ExportedType, II.22.14) to System.Private.CoreLib, which binds to the corlib. */
    if (argc == 4) {
        iron_assembly_t *facade;

        CHECK(IRON_RESULT_OK(iron_domain_load_assembly(domain, argv[3], &facade)), "the System.Runtime facade loads");
        CHECK(iron_assembly_find_type(facade, "System", "Object") == object, "System.Object is forwarded to the corlib");
        CHECK(iron_assembly_find_type(facade, "System.Collections.Generic", "IComparer`1") ==
              iron_assembly_find_type(corlib, "System.Collections.Generic", "IComparer`1"), "a generic type is forwarded to the corlib");
        CHECK(iron_assembly_find_type(facade, "System", "NoSuchType") == NULL, "a type nobody defines is not found");
    }

    iron_domain_destroy(domain);

    /* The embedding API runs the same program through the host startup the ironnet host uses. */
    {
        iron_host_config_t config;
        int exit_code = -1;

        memset(&config, 0, sizeof(config));
        config.corlib_path = argv[1];
        CHECK(IRON_RESULT_OK(iron_run_assembly(&config, argv[2], 0, NULL, &exit_code)) && exit_code == 0, "iron_run_assembly loads the corlib and runs the program");
        config.corlib_path = NULL;
        CHECK(!IRON_RESULT_OK(iron_run_assembly(&config, argv[2], 0, NULL, &exit_code)), "iron_run_assembly needs a corlib");
    }
    iron_shutdown();
    if (g_failures != 0) {
        printf("%d failure(s)\n", g_failures);
        return 1;
    }
    printf("type system tests passed\n");
    return 0;
}
