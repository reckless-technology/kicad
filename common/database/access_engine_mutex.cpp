/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "access_engine_mutex.h"

#include <wx/intl.h>
#include <wx/string.h>


std::timed_mutex& AccessEngineMutex()
{
    static auto* s_mutex = new std::timed_mutex;

    return *s_mutex;
}


std::unique_lock<std::timed_mutex> LockAccessEngine( std::chrono::steady_clock::time_point aDeadline )
{
    // A relative wait, not try_lock_until( steady_clock ): libstdc++ 14 does not compile the latter under Clang's
    // ThreadSanitizer (it defines _GLIBCXX_USE_PTHREAD_MUTEX_CLOCKLOCK as 0, which one #ifdef treats as defined)
    std::unique_lock<std::timed_mutex> lock( AccessEngineMutex(), std::defer_lock );

    // the caller asks the lock whether it owns the mutex, so the result is not needed here
    static_cast<void>( lock.try_lock_for( aDeadline - std::chrono::steady_clock::now() ) );
    return lock;
}


std::string AccessEngineBusyMessage()
{
    return _( "The Access database engine is busy with another library" ).utf8_string();
}
