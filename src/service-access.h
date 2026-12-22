// Only an explicit, separate setup operation may change the Options+ DACL.
// Preserve unrelated entries byte-for-byte. Never merge with or remove
// another entry granting broader rights to this account.
static BOOL editStopEntry(PACL src,PSID user,BOOL grant,PACL dst,DWORD bytes){
    if(!src || !IsValidAcl(src) || !src->AceCount || !IsValidSid(user) ||
       !InitializeAcl(dst,bytes,src->AclRevision))return FALSE;
    BOOL changed=FALSE;
    for(DWORD i=0;i<src->AceCount;i++){
        ACE_HEADER *ace;
        if(!GetAce(src,i,(void**)&ace))return FALSE;
        if(ace->AceType==ACCESS_ALLOWED_ACE_TYPE || ace->AceType==ACCESS_DENIED_ACE_TYPE){
            ACCESS_ALLOWED_ACE *entry=(ACCESS_ALLOWED_ACE*)ace;
            if(EqualSid(&entry->SidStart,user) && (entry->Mask&(SERVICE_STOP|GENERIC_ALL|GENERIC_EXECUTE))){
                if(grant || changed || ace->AceType!=ACCESS_ALLOWED_ACE_TYPE ||
                   ace->AceFlags || entry->Mask!=SERVICE_STOP)return FALSE;
                changed=TRUE;continue;
            }
        }
        if(grant && !changed && (ace->AceFlags&INHERITED_ACE)){
            if(!AddAccessAllowedAce(dst,src->AclRevision,SERVICE_STOP,user))return FALSE;
            changed=TRUE;
        }
        if(!AddAce(dst,src->AclRevision,MAXDWORD,ace,ace->AceSize))return FALSE;
    }
    if(grant && !changed)changed=AddAccessAllowedAce(dst,src->AclRevision,SERVICE_STOP,user);
    return changed && IsValidAcl(dst);
}

#ifndef MOUSELITE_TEST
typedef union { TOKEN_USER token; BYTE data[sizeof(TOKEN_USER)+SECURITY_MAX_SID_SIZE]; } UserInfo;
static BOOL processUser(HANDLE process,UserInfo *u){
    HANDLE token;DWORD size;
    if(!OpenProcessToken(process,TOKEN_QUERY,&token))return FALSE;
    BOOL ok=GetTokenInformation(token,TokenUser,u,sizeof *u,&size);
    CloseHandle(token);
    return ok && IsValidSid(u->token.User.Sid);
}
static BOOL writeStopEntry(SC_HANDLE svc,PSID sid,BOOL grant){
    BYTE first[8192],second[8192],data[8192+SECURITY_MAX_SID_SIZE+32];
    PACL acl=NULL,result=(PACL)data;BOOL present,def;DWORD size,len;
    SECURITY_DESCRIPTOR updated;
    if(!QueryServiceObjectSecurity(svc,DACL_SECURITY_INFORMATION,first,sizeof first,&size) ||
       !GetSecurityDescriptorDacl(first,&present,&acl,&def) || !present ||
       !editStopEntry(acl,sid,grant,result,sizeof data) ||
       !InitializeSecurityDescriptor(&updated,SECURITY_DESCRIPTOR_REVISION) ||
       !SetSecurityDescriptorDacl(&updated,TRUE,result,FALSE))return FALSE;
    // Do not replace the descriptor if an installer changed it during setup.
    return QueryServiceObjectSecurity(svc,DACL_SECURITY_INFORMATION,second,sizeof second,&len) &&
        size==len && !memcmp(first,second,len) &&
        SetServiceObjectSecurity(svc,DACL_SECURITY_INFORMATION,&updated);
}
static int accessHelper(DWORD pid,BOOL grant){
    // No service name, access mask or account ID comes from the command line.
    HANDLE owner=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);
    if(!owner)return 1;
    WCHAR caller[MAX_PATH],self[MAX_PATH];DWORD len=MAX_PATH;
    UserInfo current,parent;
    BOOL matched=QueryFullProcessImageNameW(owner,0,caller,&len) &&
        GetModuleFileNameW(NULL,self,MAX_PATH) && !lstrcmpiW(caller,self) &&
        processUser(GetCurrentProcess(),&current) && processUser(owner,&parent) &&
        EqualSid(current.token.User.Sid,parent.token.User.Sid);
    BOOL ok=FALSE;
    if(matched && WaitForSingleObject(owner,0)==WAIT_TIMEOUT){
        SC_HANDLE svc=verifiedOptionsService(READ_CONTROL|WRITE_DAC);
        if(svc){
            ok=writeStopEntry(svc,current.token.User.Sid,grant);
            CloseServiceHandle(svc);
        }
    }
    CloseHandle(owner);return ok?0:1;
}
static HANDLE launchOptionsProcess(LPCWSTR operation,BOOL elevate){
    WCHAR exe[MAX_PATH],params[80];
    DWORD len=GetModuleFileNameW(NULL,exe,MAX_PATH);
    if(!len || len>=MAX_PATH)return NULL;
    wsprintfW(params,L"%s %lu",operation,GetCurrentProcessId());
    if(!elevate){
        WCHAR command[MAX_PATH+96];wsprintfW(command,L"\"%s\" %s",exe,params);
        STARTUPINFOW startupInfo={0};startupInfo.cb=sizeof startupInfo;
        PROCESS_INFORMATION p={0};
        if(!CreateProcessW(exe,command,NULL,NULL,FALSE,0,NULL,NULL,&startupInfo,&p))return NULL;
        CloseHandle(p.hThread);return p.hProcess;
    }
    SHELLEXECUTEINFOW info={0};info.cbSize=sizeof info;info.hwnd=window;
    info.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC|SEE_MASK_FLAG_NO_UI;
    info.lpVerb=L"runas";info.lpFile=exe;info.lpParameters=params;info.nShow=SW_HIDE;
    return ShellExecuteExW(&info)?info.hProcess:NULL;
}
static BOOL canManageOptions(void){
    SC_HANDLE svc=optionsService(TRUE);
    if(!svc)return FALSE;
    CloseServiceHandle(svc);return TRUE;
}
#else
static BOOL fakeAccess;
static unsigned fakeElevations;
static BOOL canManageOptions(void){return fakeAccess;}
#endif
