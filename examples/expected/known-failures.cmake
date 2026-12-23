# Examples whose IronNet output differs from .NET (included by cmake/IronManaged.cmake). Each entry names the defect;
# remove the entry in the change that fixes it.

list(APPEND IRON_KNOWN_FAILING_EXAMPLES
    # Type objects are runtime descriptors: GetType() of a Type is not RuntimeType, and a method's generic parameter has
    # no DeclaringType (docs/review/type-system.md, "Type objects are runtime descriptors").
    GenericParameterReflectionTest
    # MemoryStream.WriteByte at Position Int32.MaxValue throws IOException; .NET throws IndexOutOfRangeException
    # (docs/review/managed-corlib.md, "MemoryStream at the Int32.MaxValue position").
    MemoryStreamLimitTest
)
