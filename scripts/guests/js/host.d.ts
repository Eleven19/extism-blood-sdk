declare module 'main' {
  export function loud(): I32;
}

declare module 'extism:host' {
  interface user {
    shout(ptr: PTR): PTR;
  }
}
