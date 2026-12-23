using System.Runtime.CompilerServices;

namespace System.Reflection
{
    /// <summary>
    /// Discovers event metadata and provides access to its accessor methods
    /// </summary>
    public abstract class EventInfo : MemberInfo
    {
        public override MemberTypes MemberType => MemberTypes.Event;
        public abstract EventAttributes Attributes { get; }
        public abstract Type EventHandlerType { get; }

        public abstract MethodInfo GetAddMethod();
        public abstract MethodInfo GetRemoveMethod();
        public abstract MethodInfo GetRaiseMethod();

        public virtual void AddEventHandler(object target, Delegate handler)
        {
            if (handler == null)
            {
                throw new ArgumentNullException("handler");
            }

            MethodInfo addMethod = GetAddMethod();
            if (addMethod == null)
            {
                throw new InvalidOperationException("Event does not have an add accessor.");
            }
            addMethod.Invoke(target, new object[] { handler });
        }

        public virtual void RemoveEventHandler(object target, Delegate handler)
        {
            if (handler == null)
            {
                throw new ArgumentNullException("handler");
            }

            MethodInfo removeMethod = GetRemoveMethod();
            if (removeMethod == null)
            {
                throw new InvalidOperationException("Event does not have a remove accessor.");
            }
            removeMethod.Invoke(target, new object[] { handler });
        }

        public override bool Equals(object obj) => base.Equals(obj);

        public override int GetHashCode() => base.GetHashCode();

        public static bool operator ==(EventInfo left, EventInfo right)
        {
            return ReferenceEquals(left, right) || (left is not null && right is not null && left.Equals(right));
        }

        public static bool operator !=(EventInfo left, EventInfo right) => !(left == right);
    }
}
