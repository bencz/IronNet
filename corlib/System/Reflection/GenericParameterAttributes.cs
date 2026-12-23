using System.Runtime.CompilerServices;

namespace System.Reflection
{
    [Flags]
    public enum GenericParameterAttributes
    {
        None = 0,
        Covariant = 0x0001,
        Contravariant = 0x0002,
        VarianceMask = 0x0003,
        ReferenceTypeConstraint = 0x0004,
        NotNullableValueTypeConstraint = 0x0008,
        DefaultConstructorConstraint = 0x0010,
        SpecialConstraintMask = 0x001C
    }
}
