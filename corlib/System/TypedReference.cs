namespace System
{
    public ref struct TypedReference
    {
        public static Type GetTargetType(TypedReference value)
        {
            return __reftype(value);
        }

        public override bool Equals(object other)
        {
            throw new NotSupportedException("TypedReference cannot be boxed.");
        }

        public override int GetHashCode()
        {
            Type targetType = __reftype(this);
            return targetType == null ? 0 : targetType.GetHashCode();
        }
    }
}
